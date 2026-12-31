# GitTest 가 쓰는 시험용 웹 저장소. 로그인이 필요하고, reader 는 받기만 할 수 있다.
# 사용법: python3 GitServer.py 빈폴더 포트
# 이 PC 안에서만 접속되며, 아래의 이름과 암호는 시험에만 쓰는 값이다.

import base64
import os
import subprocess
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = os.path.abspath(sys.argv[1])
PORT = int(sys.argv[2])
USERS = {"writer": "test", "reader": "test"}
BACKEND = os.path.join(subprocess.check_output(["git", "--exec-path"], text=True).strip(), "git-http-backend")


def make_repository():
    bare = os.path.join(ROOT, "team", "app.git")
    work = os.path.join(ROOT, "work")
    identity = ["-c", "user.name=test", "-c", "user.email=test@example.com"]
    subprocess.check_call(["git", "init", "-q", "--bare", "-b", "main", bare])
    subprocess.check_call(["git", "init", "-q", "-b", "main", work])
    with open(os.path.join(work, "readme.txt"), "w") as file:
        file.write("hello\n")
    with open(os.path.join(work, "data.bin"), "wb") as file:
        file.write(os.urandom(3000000))
    subprocess.check_call(["git", "add", "-A"], cwd=work)
    subprocess.check_call(["git", *identity, "commit", "-qm", "first"], cwd=work)
    subprocess.check_call(["git", "push", "-q", bare, "main"], cwd=work)


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.0"

    def log_message(self, *arguments):
        pass

    def get_user(self):
        value = self.headers.get("Authorization", "")
        if not value.startswith("Basic "):
            return None
        name, _, password = base64.b64decode(value[6:]).decode().partition(":")
        if USERS.get(name) != password:
            return None
        return name

    def refuse(self, code):
        self.send_response(code)
        if code == 401:
            self.send_header("WWW-Authenticate", 'Basic realm="git"')
        self.end_headers()

    def run(self):
        user = self.get_user()
        path, _, query = self.path.partition("?")
        if user is None:
            self.refuse(401)
            return
        if path.startswith("/slow/"):
            time.sleep(60)
            return
        if "receive-pack" in self.path and user != "writer":
            self.refuse(403)
            return

        length = int(self.headers.get("Content-Length") or 0)
        body = self.rfile.read(length)
        if self.headers.get("Transfer-Encoding") == "chunked":
            while True:
                size = int(self.rfile.readline().strip(), 16)
                body += self.rfile.read(size)
                self.rfile.readline()
                if size == 0:
                    break
        environment = {
            "PATH": os.environ["PATH"],
            "GIT_PROJECT_ROOT": ROOT,
            "GIT_HTTP_EXPORT_ALL": "1",
            "REMOTE_USER": user,
            "REMOTE_ADDR": "127.0.0.1",
            "REQUEST_METHOD": self.command,
            "PATH_INFO": path,
            "QUERY_STRING": query,
            "CONTENT_TYPE": self.headers.get("Content-Type", ""),
            "CONTENT_LENGTH": str(len(body)),
            "HTTP_CONTENT_ENCODING": self.headers.get("Content-Encoding", ""),
            "GIT_PROTOCOL": self.headers.get("Git-Protocol", ""),
        }
        result = subprocess.run([BACKEND], input=body, env=environment, stdout=subprocess.PIPE)
        head, _, content = result.stdout.partition(b"\r\n\r\n")
        status = 200
        headers = []
        for line in head.decode().split("\r\n"):
            name, _, value = line.partition(": ")
            if name == "Status":
                status = int(value.split()[0])
            elif name:
                headers.append((name, value))
        self.send_response(status)
        for name, value in headers:
            self.send_header(name, value)
        self.end_headers()
        self.wfile.write(content)

    do_GET = run
    do_POST = run


make_repository()
ThreadingHTTPServer(("127.0.0.1", PORT), Handler).serve_forever()
