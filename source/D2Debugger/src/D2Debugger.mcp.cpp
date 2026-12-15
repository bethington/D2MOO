// D2Debugger.mcp.cpp -- WS-5 in-process HTTP control server.
//
// A minimal localhost-ONLY HTTP/1.1 server (raw Winsock) that exposes the MCP
// control surface routed by D2Mcp_HandleRequest (D2Debugger.LiveDispatch.cpp).
// This lets an external agent (the d2debugger-mcp bridge, GRADUATED_CONFORMANCE
// _PIPELINE_PLAN.md WS-5) read dispatcher/profiler state and drive shadow-proving
// without a human clicking the ImGui panel -- the keystone for autonomous proving.
//
// SECURITY: binds 127.0.0.1 only (never a routable interface). A non-elevated
// client (curl / the MCP bridge) can still reach this loopback socket even
// though the game process is elevated -- TCP loopback isn't gated by elevation.
//
// ...which is exactly why loopback-only is NOT sufficient on its own: the user's
// BROWSER also runs on this machine. Measured 2026-08-07: this server answered a
// cross-origin POST from any web page, because it sent `Access-Control-Allow-
// Origin: *` AND accepted a JSON body under ANY Content-Type (even none). A POST
// with `text/plain` and no custom headers is a CORS *simple request*, so a browser
// sends it with NO preflight -- meaning any site visited while the game ran could
// reach /asset/poke (arbitrary DWORD write) and /oracle (arbitrary in-process
// call, any convention) inside this ELEVATED process, and ACAO:* let it read the
// replies. That is drive-by RCE, not a theoretical CSRF.
//
// GUARD: reject any request carrying browser-fetch metadata (`Origin:` or
// `Sec-Fetch-Site:`) with 403, and emit no CORS headers at all. Every legitimate
// client here is a non-browser HTTP client (Python urllib in fun-doc / D2MOO
// tooling, asset-studio's server-side proxy, curl, the MCP bridge) and none of
// them send those headers; browsers always do. This mirrors the guard the two
// sibling services already use -- Ghidra :8089 and the fun-doc dashboard :5000
// both 403 any request bearing an Origin.
//
// winsock2 MUST precede windows.h (else winsock.h v1 gets pulled in and clashes).
#include <winsock2.h>
#include <ws2tcpip.h>
#include <Windows.h>
#include <string>
#include <cstdio>
#include <cctype>
#pragma comment(lib, "ws2_32.lib")

// Router, defined in D2Debugger.LiveDispatch.cpp (same DLL/CRT).
std::string D2Mcp_HandleRequest(const std::string& method, const std::string& path, const std::string& body);

// Patch-system routes (D2Debugger.patchroutes.cpp). Returns true and fills
// `out` when it owns the path; false to fall through to the main router. Kept
// separate so the patch surface does not have to be threaded into the 3,200-line
// LiveDispatch router, and so the two evolve independently.
bool D2PatchRoutes_Handle(const std::string& method, const std::string& path,
                          const std::string& body, std::string& out);

// This process's control port. Slot 0 == 8790 (unchanged, so every existing
// client keeps working); slot N == 8790+N so a second instance can bind at all.
extern "C" int D2Instance_ControlPort(void);

namespace
{
	// The listening port is resolved at bind time from the instance slot; this is
	// only the historical default, kept for the log line's sake.
	const unsigned short kPort = 8790; // 127.0.0.1:8790 -- slot 0; +slot for others.

	// True if the header region contains `name` as the start of a header LINE.
	// `lower` must already be lowercased; `name` must be lowercase and end in ':'.
	// Matching on "\r\n<name>" (never a bare substring) keeps this from firing on
	// a header whose NAME merely ends in the sought token -- e.g. a response-style
	// "access-control-allow-origin:" must not read as a request "origin:".
	// The request line is always first, so a real header can never sit at offset 0.
	bool HasHeaderLine(const std::string& lower, const char* name)
	{
		return lower.find(std::string("\r\n") + name) != std::string::npos;
	}

	// Read one HTTP request. Fills method/path/body, and sets `browserFetch` when
	// the request carries browser-only fetch metadata (see the SECURITY note at the
	// top of this file). Returns "" on success or a short error tag. Handles
	// Content-Length bodies; one request per connection.
	const char* ReadRequest(SOCKET s, std::string& method, std::string& path, std::string& body,
	                        bool& browserFetch)
	{
		browserFetch = false;
		std::string data;
		char buf[4096];
		size_t headerEnd = std::string::npos;
		while ((headerEnd = data.find("\r\n\r\n")) == std::string::npos)
		{
			int r = recv(s, buf, sizeof(buf), 0);
			if (r <= 0) return "recv-fail";
			data.append(buf, r);
			if (data.size() > (1u << 20)) return "headers-too-large";
		}

		size_t sp1 = data.find(' ');
		size_t sp2 = (sp1 == std::string::npos) ? std::string::npos : data.find(' ', sp1 + 1);
		if (sp1 == std::string::npos || sp2 == std::string::npos) return "bad-request-line";
		method = data.substr(0, sp1);
		path   = data.substr(sp1 + 1, sp2 - sp1 - 1);

		// Content-Length (case-insensitive), only within the header region.
		size_t cl = 0;
		{
			std::string lower = data.substr(0, headerEnd);
			for (char& ch : lower) ch = (char)tolower((unsigned char)ch);
			size_t p = lower.find("content-length:");
			if (p != std::string::npos)
				cl = strtoul(data.c_str() + p + 15, nullptr, 10);

			// Browser-fetch metadata => this came from a web page, not our tooling.
			// `Origin` is sent by browsers on every cross-origin request and on all
			// POSTs; `Sec-Fetch-Site` rides along on every modern browser fetch
			// (including no-cors GETs that omit Origin), so together they cover the
			// simple-request path that needs no preflight.
			browserFetch = HasHeaderLine(lower, "origin:")
			            || HasHeaderLine(lower, "sec-fetch-site:");
		}

		body = data.substr(headerEnd + 4);
		while (body.size() < cl)
		{
			int r = recv(s, buf, sizeof(buf), 0);
			if (r <= 0) break;
			body.append(buf, r);
			if (body.size() > (1u << 20)) return "body-too-large";
		}
		return "";
	}

	void SendResponse(SOCKET s, const std::string& body, int code = 200)
	{
		const char* status =
			code == 200 ? "200 OK" :
			code == 403 ? "403 Forbidden" :
			code == 404 ? "404 Not Found" : "400 Bad Request";
		// NO Access-Control-* headers, deliberately. Without ACAO a browser cannot
		// READ a reply even if a request slips through; combined with the 403 guard
		// in ServerThread it also cannot usefully SEND one. Re-adding ACAO:* here
		// silently restores the drive-by RCE described at the top of this file.
		char hdr[320];
		_snprintf_s(hdr, sizeof(hdr), _TRUNCATE,
			"HTTP/1.1 %s\r\n"
			"Content-Type: application/json\r\n"
			"Content-Length: %zu\r\n"
			"Connection: close\r\n"
			"X-Content-Type-Options: nosniff\r\n\r\n",
			status, body.size());
		send(s, hdr, (int)strlen(hdr), 0);
		if (!body.empty()) send(s, body.c_str(), (int)body.size(), 0);
	}

	// SEH-guarded call into the router: a faulting handler (e.g. a bad
	// direct-call oracle later) must not take down the game. Kept in its own
	// function with NO C++ objects requiring unwinding (C2712) -- it only
	// touches the global g_respTmp via a plain helper.
	std::string g_respTmp;
	void DoHandle(const std::string* m, const std::string* p, const std::string* b)
	{
		g_respTmp = D2Mcp_HandleRequest(*m, *p, *b);
	}
	bool SafeHandle(const std::string* m, const std::string* p, const std::string* b)
	{
		__try { DoHandle(m, p, b); return true; }
		__except (EXCEPTION_EXECUTE_HANDLER) { return false; }
	}

	// SEH-guarded ReadRequest: previously the socket-read/parse path ran totally
	// unprotected -- a fault or runaway allocation there would kill this whole
	// per-connection loop, taking the listening socket down PERMANENTLY (no
	// retry, no restart short of relaunching the game). Found the hard way,
	// 2026-07-07: the server stopped accepting connections entirely mid-session
	// with no crash dialog/Application-Error event (ruling out a classic
	// unhandled process-wide fault) -- this was the one unguarded gap in the
	// per-connection path. Same "no C++ objects needing unwinding in the __try
	// function" (C2712) pattern as DoHandle/SafeHandle above: method/path/body
	// live in the CALLER's frame (ServerThread), only pointers cross here.
	const char* g_readErrTmp = nullptr;
	void DoReadRequest(SOCKET cli, std::string* method, std::string* path, std::string* body, bool* browserFetch)
	{
		g_readErrTmp = ReadRequest(cli, *method, *path, *body, *browserFetch);
	}
	bool SafeReadRequest(SOCKET cli, std::string* method, std::string* path, std::string* body,
	                     bool* browserFetch, const char** errOut)
	{
		__try { DoReadRequest(cli, method, path, body, browserFetch); *errOut = g_readErrTmp; return true; }
		__except (EXCEPTION_EXECUTE_HANDLER) { *errOut = "read-exception"; return false; }
	}

	DWORD WINAPI ServerThread(LPVOID)
	{
		WSADATA wsa;
		if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 1;

		SOCKET srv = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		if (srv == INVALID_SOCKET) return 1;
		BOOL yes = TRUE;
		setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, (char*)&yes, sizeof(yes));

		sockaddr_in addr{};
		addr.sin_family = AF_INET;
		addr.sin_port = htons((unsigned short)D2Instance_ControlPort()); // 8790 + slot
		inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr); // loopback ONLY
		if (bind(srv, (sockaddr*)&addr, sizeof(addr)) != 0) { closesocket(srv); return 1; }
		if (listen(srv, 16) != 0) { closesocket(srv); return 1; }

		for (;;)
		{
			SOCKET cli = accept(srv, nullptr, nullptr);
			if (cli == INVALID_SOCKET) continue;

			std::string method, path, body;
			const char* e = nullptr;
			bool browserFetch = false;
			if (!SafeReadRequest(cli, &method, &path, &body, &browserFetch, &e))
			{
				// A fault during read/parse -- close THIS connection only, keep
				// accepting (this is exactly the gap that used to take the whole
				// listening socket down permanently).
				closesocket(cli);
				continue;
			}
			if (e && e[0])
			{
				SendResponse(cli, std::string("{\"ok\":false,\"error\":\"") + e + "\"}", 400);
				closesocket(cli);
				continue;
			}
			// CSRF / drive-by-RCE guard. See the SECURITY note at the top of this
			// file: this process is ELEVATED and exposes arbitrary memory writes
			// (/asset/poke) and arbitrary in-process calls (/oracle), so a request
			// originating from a web page must never reach the router.
			if (browserFetch)
			{
				SendResponse(cli,
					"{\"ok\":false,\"error\":\"Cross-origin request refused. This control "
					"server is for local tooling only and rejects browser-originated "
					"requests to prevent CSRF / DNS-rebinding against an elevated "
					"process.\"}", 403);
				closesocket(cli);
				continue;
			}
			// CORS preflight exists only to serve browsers, and browsers are not
			// clients here -- refuse rather than advertise permissive methods.
			if (method == "OPTIONS")
			{
				SendResponse(cli, "{\"ok\":false,\"error\":\"CORS not supported\"}", 403);
				closesocket(cli);
				continue;
			}

			// Patch/instance routes first -- they are cheap, pure reads/writes of
			// the patch registry and never touch game memory, so they stay out of
			// the oracle router's heavier path (and out of its file).
			std::string patchResp;
			if (D2PatchRoutes_Handle(method, path, body, patchResp))
			{
				SendResponse(cli, patchResp);
				closesocket(cli);
				continue;
			}

			std::string resp = SafeHandle(&method, &path, &body)
				? g_respTmp
				: std::string("{\"ok\":false,\"error\":\"handler-exception\"}");
			SendResponse(cli, resp);
			closesocket(cli);
		}
	}

	// WATCHDOG / REVIVE PATH. The per-connection path is SEH-guarded, but a fault
	// that ESCAPES SEH -- an oracle call with a wrong calling convention or a
	// garbage/jump-table target that corrupts the stack -- terminates ServerThread
	// while the game PROCESS survives (observed twice, 2026-07-07: :8790 went dead
	// with the game still running, forcing a full relaunch). WaitForSingleObject
	// signals whenever the thread ends for ANY reason (clean return OR exception
	// termination), so this supervisor simply respawns it. A bad vector now kills
	// at most ONE request; the socket rebinds (SO_REUSEADDR) and proving resumes,
	// instead of the whole conformance session being lost. This is the missing
	// "revive path" the graduated-conformance memory flagged.
	DWORD WINAPI WatchdogThread(LPVOID)
	{
		for (;;)
		{
			HANDLE h = CreateThread(nullptr, 0, ServerThread, nullptr, 0, nullptr);
			if (!h) { Sleep(1000); continue; }
			WaitForSingleObject(h, INFINITE); // returns only if ServerThread DIED
			CloseHandle(h);
			Sleep(500);                       // brief backoff, then revive
		}
	}
}

// Start the control server once (idempotent). Called from D2Debugger startup.
// Starts the WATCHDOG, which owns + respawns the actual accept-loop thread.
void D2Mcp_StartServer()
{
	static bool started = false;
	if (started) return;
	started = true;
	CreateThread(nullptr, 0, WatchdogThread, nullptr, 0, nullptr);
}
