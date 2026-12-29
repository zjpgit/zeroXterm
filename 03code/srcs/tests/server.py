"""Isolated loopback fixture. No local shell, external host or real credentials."""
import asyncio
import pathlib
import posixpath
import shlex
import tempfile
import asyncssh


class TestLogin(asyncssh.SSHServer):
    def begin_auth(self, username):
        return True

    def password_auth_supported(self):
        return True

    def validate_password(self, username, password):
        return username in ("test", "ops") and password == "fixture"


class PlainSession(asyncssh.SSHServerSession):
    def connection_made(self, channel):
        self.channel = channel

    def exec_requested(self, command):
        return False

    def shell_requested(self):
        return True

    def data_received(self, data, datatype):
        self.channel.write("result:" + data)


class PlainServer(TestLogin):
    def session_requested(self):
        return PlainSession()


class Files(asyncssh.SFTPServer):
    def readlink(self, path):
        if path == b"/proc/7321/cwd":
            return self.channel.get_connection().get_extra_info("fixture_cwd").encode()
        return super().readlink(path)

    async def scandir(self, path):
        if path.endswith(b"denied"):
            raise asyncssh.SFTPPermissionDenied("denied")
        async for entry in super().scandir(path):
            yield entry

    def lstat(self, path):
        if path.endswith(b"shortcut"):
            return asyncssh.SFTPAttrs(permissions=0o120777)
        return super().lstat(path)

    async def read(self, file_obj, offset, size):
        if "large" in str(file_obj.name):
            await asyncio.sleep(0.012)
        return super().read(file_obj, offset, size)


async def shell(process):
    conn = process.channel.get_connection()
    conn.set_extra_info(fixture_cwd="/")
    if process.command and "zeroXterm:%s" in process.command:
        process.stdout.write("\x1b]777;zeroXterm:7321\x07")
    process.stdout.write("ready 中文\r\n")
    pending = ""
    while True:
        try:
            char = await process.stdin.read(1)
        except asyncssh.TerminalSizeChanged:
            continue
        if not char:
            return
        if char not in "\r\n":
            pending += char
            continue
        command, pending = pending, ""
        if command.strip().startswith("cd "):
            arg = shlex.split(command)[1]
            cwd = posixpath.normpath(posixpath.join(conn.get_extra_info("fixture_cwd"), arg))
            if cwd in ["/", "/testdata", "/testdata/empty", "/a b"]:
                conn.set_extra_info(fixture_cwd=cwd)
            else:
                process.stdout.write("cd: no such directory\r\n")
        if command.strip() == "osc":
            process.stdout.write("\x1b]7;file://localhost/a%20b\x07")
        if command.strip() == "rapid":
            process.stdout.write("\x1b]7;file:///testdata\x07\x1b]7;file:///a%20b\x07")
        if command.strip() == "drop":
            process.channel.get_connection().abort()
            return
        process.stdout.write("result:" + command.strip() + "\r\n")


async def main():
    with tempfile.TemporaryDirectory() as tmp:
        root = pathlib.Path(tmp)
        folder = root / "testdata"
        folder.mkdir()
        (folder / "empty").mkdir()
        (folder / ".hidden").write_bytes(b"")
        (folder / "中文.bin").write_bytes(bytes(range(256)) * 1000)
        (root / "a b").mkdir()
        (root / "denied").mkdir()
        (root / "shortcut").write_bytes(b"skip")
        (root / "large").write_bytes(bytes(range(256)) * 65536)
        key = asyncssh.generate_private_key("ecdsa-sha2-nistp256")
        listeners = []
        for with_files in (True, False):
            listener = await asyncssh.create_server(
                TestLogin if with_files else PlainServer, "127.0.0.1", 0, server_host_keys=[key],
                process_factory=shell if with_files else None, line_editor=False,
                sftp_factory=(lambda ch: Files(ch, chroot=tmp)) if with_files else None)
            listeners.append(listener)
        print(*(listener.get_port() for listener in listeners),
              key.get_fingerprint(), flush=True)
        await asyncio.Event().wait()


asyncio.run(main())
