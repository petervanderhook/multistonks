"""Signed updates for the native Linux Steam client."""
from contextlib import contextmanager
import fcntl
import io
import json
import os
from pathlib import Path
import re
import stat
import sys
import tempfile
from urllib.error import HTTPError
from urllib.parse import urlsplit
from urllib.request import HTTPRedirectHandler, Request, build_opener
from zipfile import ZipFile

REPO = "petervanderhook/multistonks"
API = f"https://api.github.com/repos/{REPO}/releases"
LINUX = re.compile(r"linux-([1-9][0-9]{0,5}(?:\.[1-9][0-9]{0,5})?)")
FILES = {"MultiStonks.sh", "update.py", "libmultistonks.so",
         "stonks_multiplayer.meow", "MbedTLS.txt"}
PUBLIC_KEY = b"""-----BEGIN PUBLIC KEY-----
MIIBojANBgkqhkiG9w0BAQEFAAOCAY8AMIIBigKCAYEA8adPM++5T5uLmpxrkm8T
Frup3Gne3JSK8d/44VjWGmqJYsY1pyyduC670HOX/TyH2U2bvC9nYMbGSzl2Od1R
bXajPfsk1Oli3gJaLbj5oNYn0Nvt8Q4CzIh8UOh6PzbTXJRbRA6SNF1Z35x+xzoJ
JU+IFiXojX1qIHFbVNypeDlbimdYrtRRYZRewxtXk7ubzZyj9DmATJ3kAdhArZD1
vzxJjfsYXRiK9CB/jzhvY0vqF3sVSTwiTyj2X7wJrwQu+iSHtD5UtToixXrp6xQw
UuJlTna42d1zitm+OJesaWEPuRK+eQemcO2KOg6WNuDdJj7W45W0Z4IfDF6NiNJ8
NeO3QU0L/WqgMc9T/gxCAUxdslDVGiG130tM4G2L8DZYCsgUgVt9dERx4a+Y9l+2
engH4ud4dzUFExzZTw6yDBbQJrEYdV3vICbYgvpuoEVNhqStoLYh5+xFedVYnND+
kr6BG8SkFasRXitBXsP63NgSCLFys8KBRxklu//7rIJJAgMBAAE=
-----END PUBLIC KEY-----
"""


class AssetRedirect(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        url = urlsplit(newurl)
        if url.scheme != "https" or url.netloc not in {
                "release-assets.githubusercontent.com", "objects.githubusercontent.com"}:
            raise ValueError("Unexpected asset redirect")
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def fetch(path, limit):
    accept = "application/octet-stream" if path.startswith("/assets/") else "application/vnd.github+json"
    request = Request(API + path, headers={"Accept": accept, "User-Agent": "MultiStonks-Linux"})
    with build_opener(AssetRedirect).open(request, timeout=6) as response:
        data = response.read(limit + 1)
        if len(data) > limit:
            raise ValueError("Download too large")
        return data


def version(number):
    return tuple(map(int, number.split(".")))


def newest(data, current):
    candidate = None
    for release in data:
        tag = LINUX.fullmatch(release["tag_name"])
        if tag and not release["draft"] and not release["prerelease"]:
            if version(tag[1]) > version(current):
                current, candidate = tag[1], release
    return current, candidate


def asset(release, name, limit):
    item, = (a for a in release["assets"] if a["name"] == name and a["state"] == "uploaded")
    if type(item["id"]) is not int or item["id"] <= 0 or not 0 < item["size"] <= limit:
        raise ValueError("Invalid release asset")
    data = fetch(f"/assets/{item['id']}", limit)
    if len(data) != item["size"]:
        raise ValueError("Incomplete download")
    return data


def install(root, target, archive, signature):
    from cryptography.hazmat.primitives import hashes, serialization
    from cryptography.hazmat.primitives.asymmetric import padding
    key = serialization.load_pem_public_key(PUBLIC_KEY)
    key.verify(signature, archive, padding.PKCS1v15(), hashes.SHA256())

    cache = root / ".multistonks-updates"
    cache.mkdir(mode=0o700, exist_ok=True)
    info = cache.lstat()
    if not stat.S_ISDIR(info.st_mode) or info.st_uid != os.getuid() or stat.S_IMODE(info.st_mode) != 0o700:
        raise ValueError("Unsafe update directory")
    with ZipFile(io.BytesIO(archive)) as bundle, tempfile.TemporaryDirectory(dir=cache) as stage:
        if set(bundle.namelist()) != FILES or len(bundle.infolist()) != len(FILES):
            raise ValueError("Unexpected package contents")
        payload = Path(stage) / "release"
        payload.mkdir(mode=0o700)
        for entry in bundle.infolist():
            if not 0 < entry.file_size <= 16 << 20 or stat.S_ISLNK(entry.external_attr >> 16):
                raise ValueError("Invalid package entry")
            path = payload / entry.filename
            path.write_bytes(bundle.read(entry))
        launcher = payload / "MultiStonks.sh"
        if re.findall(rb"^version=(.+)$", launcher.read_bytes(), re.M) != [target.encode()]:
            raise ValueError("Signed version differs from tag")
        launcher.chmod(0o700)
        payload.rename(cache / target)


@contextmanager
def open_directory(root):
    fd = os.open(root, os.O_RDONLY | os.O_DIRECTORY)
    try:
        yield fd
    finally:
        os.close(fd)


def main(root, current, action):
    with open_directory(root) as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        data = json.loads(fetch("?per_page=100", 4 << 20))
        target, release = newest(data, current)
        if not release:
            if action == "--check-updates":
                print(f"MultiStonks Linux {current} is up to date.")
            return
        name = f"MultiStonks-Linux-{target}.zip"
        signature = asset(release, name + ".sig", 384)
        archive = asset(release, name, 8 << 20)
        install(root, target, archive, signature)
        print(f"Updated MultiStonks Linux to {target}.")


if __name__ == "__main__":
    try:
        main(Path(sys.argv[1]), sys.argv[2], sys.argv[3])
    except HTTPError as exc:
        sys.exit(f"GitHub returned {exc.code}. Try again later.")
    except ImportError:
        sys.exit("Linux updates require python3-cryptography.")
    except Exception:
        sys.exit("Linux update failed. Your installed version is unchanged.")
