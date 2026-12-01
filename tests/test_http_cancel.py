# SPDX-License-Identifier: MIT
import http.server, subprocess, sys, threading, time
class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version="HTTP/1.1"
    def log_message(self,*args): pass
    def do_POST(self):
        self.rfile.read(int(self.headers.get("Content-Length","0")))
        self.do_GET()
    def do_GET(self):
        payload=b"complete" if self.path=="/ok" else b"x"*1024
        self.send_response(200);self.send_header("Content-Length",str(len(payload)));self.end_headers()
        try:
            if self.path=="/slow":
                for c in payload: self.wfile.write(bytes([c]));self.wfile.flush();time.sleep(.01)
            else:self.wfile.write(payload)
        except (BrokenPipeError,ConnectionResetError):pass
server=http.server.ThreadingHTTPServer(("127.0.0.1",0),Handler);server.daemon_threads=True
thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
try:subprocess.run([sys.argv[1],"http://127.0.0.1:"+str(server.server_port)],check=True,timeout=5)
finally:server.shutdown();server.server_close();thread.join()
