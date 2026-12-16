"""Scan Pinewater releases with the OpenWater privacy checks (MIT) without printing paths or matched data. Python 3.10+."""
import argparse
from hashlib import sha256
import os
from pathlib import Path, PurePosixPath
import re
import stat
import sys
import tempfile
from urllib.parse import unquote_to_bytes
import zipfile
from check_cooked import check_containers, ContainerError

BLOCK = 2 * 1024 * 1024
OVERLAP = 4096
CONTAINERS = {".pak", ".utoc", ".ucas"}
PRIVATE_DIRS = {".git", ".vs", "saved", "intermediate", "deriveddatacache", "__pycache__", ".ssh"}
PRIVATE_FILES = {".pdb", ".ipdb", ".iobj", ".ilk", ".dmp", ".mdmp", ".obj", ".exp",
                 ".log", ".map", ".pfx", ".key", ".pem", ".rdi", ".lib", ".bak", ".exe", ".dll", ".symbols"}
ARCHIVES = {".zip", ".7z", ".rar", ".gz", ".tar", ".tgz", ".bundle"}
PROFILE = re.compile(rb"(?:^|/)(?:users|home|documents and settings)/+[^/\x00<>\" \r\n]")
SHARE = re.compile(rb'(?:^|[\0 \t:=(\'"])\\\\([a-z0-9_.-]{2,128})\\([a-z0-9$._-]{2,64})(?=\\|\0|[\r\n\t\'"]|$)')
SID = re.compile(rb"s-1-5-21-\d{5,}-\d{5,}-\d{5,}-\d+")
MACHINE = re.compile(rb"\b(?:desktop|laptop)-(?=[a-z0-9]{0,6}\d)[a-z0-9]{7}\b")
SECRET = re.compile(rb"(?:gh[pousr]_[a-z0-9_]{26,}|github_pat_[a-z0-9_]{30,}|"
                    rb"-----begin [a-z0-9 ]{0,20}private key-----)")
ACCESS_KEY = re.compile(rb"(?:AKIA|ASIA)[A-Z0-9]{16}")
DOMAIN = re.compile(rb"@[a-z0-9][a-z0-9.-]{0,124}\.[a-z]{2,24}\b")
WIDE_DOMAIN = re.compile(rb"@\0(?:[a-z0-9.-]\0){1,125}\.\0(?:[a-z]\0){2,24}(?![a-z]\0)")
LOCAL = re.compile(rb"[a-z0-9_.%+-]{1,64}$")
MEDIA_TAGS = {
    ".png": (b"eXIf", b"iTXt", b"zTXt", b"tEXt", b"iCCP"),
    ".webp": (b"EXIF", b"XMP ", b"ICCP"),
    ".mp4": (b"\xa9xyz", b"\xa9ART", b"\xa9aut", b"\xa9wrt", b"\xa9nam", b"\xa9cmt",
             b"com.apple.quicktime.", b"XMP_", b"Exif\x00\x00"),
}


class Rejected(Exception):
    """Only put fixed reason codes and non-sensitive locators in this exception."""


def reject(reason, name=""):
    # A filename may be the leak. Hash it so a maintainer can find it offline.
    location = f" (entry {sha256(name.encode('utf-8')).hexdigest()[:12]})" if name else ""
    raise Rejected(reason + location)


def private_values():
    """Release builds require an independent deny list, never bundled or logged."""
    source = os.environ.get("OPENLEVELKIT_RELEASE_CHECKS")
    if not source:
        reject("set OPENLEVELKIT_RELEASE_CHECKS to an external UTF-8 file")
    file = Path(source).resolve(strict=True)
    if file.is_relative_to(Path(__file__).resolve().parents[1]):
        reject("use an external checks file")
    terms = [s.strip() for s in file.read_text(encoding="utf-8-sig").splitlines() if s.strip()]
    if not terms:
        reject("empty checks file")
    yield from terms
    for key in ("COMPUTERNAME", "HOSTNAME", "USERPROFILE", "LOCALAPPDATA",
                "APPDATA", "OneDrive", "GITHUB_WORKSPACE", "UE_59_ROOT"):
        if value := os.environ.get(key):
            if len(value) > 3:
                yield value
    if os.environ.get("USERNAME") and os.environ.get("USERDOMAIN"):
        yield os.environ["USERDOMAIN"] + "\\" + os.environ["USERNAME"]
    yield str(Path(__file__).resolve().parents[1])


def bundled_contact(filename, local, domain):
    # Exact contact from the engine's bundled plugin metadata. Local terms still take priority.
    return (filename in ("bridge.uplugin", "pinewater.upluginmanifest", "pinewater-wasm.pak")
            and (local, domain) == (b"support", b"quixel.com"))


def check_emails(data, name):
    for width, pattern in ((1, DOMAIN), (2, WIDE_DOMAIN)):
        for match in pattern.finditer(data):
            start = match.start()
            context = data[max(0, start - 64 * width):start]
            if width == 2:
                context = context[len(context) % 2::2]
            user = LOCAL.search(context)
            if not user:
                continue
            local, domain = user[0], match[0][width::width]
            if local.startswith((b".", b"-")) or local.endswith(b".") or b".." in domain:
                continue
            # Short sequences in machine code and compressed textures need plausible
            # boundaries. Still detect short addresses in fields and C strings.
            if width == 1 and len(local) + len(domain) < 12 and b"\0" in data:
                left = start - len(local)
                if (data[max(0, left-1):left] not in b"\0\t\r\n \"'<[(:=,"
                        or data[match.end():match.end()+1] not in b"\0\t\r\n \"'>]),;"):
                    continue
            if not bundled_contact(PurePosixPath(name).name.casefold(), local, domain):
                reject("email address", name)


def check_media(data, name):
    # Reject common creator, location and free-text fields, including compressed
    # PNG text. Our JPEGs carry only a short FFmpeg encoder version comment.
    ext = PurePosixPath(name).suffix.casefold()
    if any(tag in data for tag in MEDIA_TAGS.get(ext, ())):
        reject("media metadata requires review", name)
    if ext in (".jpg", ".jpeg"):
        if b"\xff\xe1" in data or b"\xff\xed" in data:
            reject("JPEG metadata requires review", name)
        for marker in re.finditer(b"\xff\xfe", data):
            start = marker.end()
            length = int.from_bytes(data[start:start+2], "big")
            if not re.fullmatch(rb"Lavc[\d.]{1,24}\0?", data[start+2:start+length]):
                reject("JPEG comment requires review", name)


def check_shares(raw, name):
    # Concatenating NUL-separated strings can manufacture a UNC path. Look for
    # actual narrow / wide prefixes, then examine only the adjacent field.
    def candidates():
        if b"\\\\" in raw:
            yield raw
        for marker in re.finditer(rb"\\\0\\\0", raw):
            pos = marker.start()
            yield raw[pos-2 if pos >= 2 else pos:pos+410:2]

    for text in candidates():
        for match in SHARE.finditer(text):
            host, share = match.groups()
            filename = PurePosixPath(name).name.casefold()
            if filename == "baseengine.ini" and (host, share) == (b"epicgames.net", b"root"):
                continue
            # The Wasm pak stores BaseEngine.ini uncompressed. Only the stock
            # config line may appear here. Check the extracted files again.
            key = b"configpathprefix"
            if (filename == "pinewater-wasm.pak" and (host, share) == (b"epicgames.net", b"root")
                    and text[max(0, match.start()-len(key)-1):match.start()] in (key, b"\n"+key)
                    and text.startswith(b"\\home" b"\r\n", match.end())):
                continue
            reject("network share", name)


class Policy:
    def __init__(self, terms=None):
        self.literals = set()
        self.account = None
        if terms is None and os.environ.get("USERNAME"):
            # Short account names can also be ordinary English words.
            # Check those as named fields, even without a profile directory.
            account = re.escape(os.environ["USERNAME"].encode().lower())
            self.account = re.compile(rb'\b(?:username|user|author|owner|createdby|loginname)["\x27 ]{0,8}'
                                      rb'[:=]["\x27 \t]{0,8}' + account + rb'(?![\w.-])')
        for s in private_values() if terms is None else terms:
            s = s.strip().replace("\\", "/")
            if not s or len(s.encode()) > OVERLAP // 4:
                reject("invalid private term")
            self.literals.add(s.casefold().encode())
            if not s.isascii():
                for spelling in (s, s.upper(), s.title(), s.casefold()):
                    for encoding in ("utf-8", "utf-16le", "utf-16be"):
                        self.literals.add(spelling.encode(encoding).lower().replace(b"\0", b"").replace(b"\\", b"/"))

    def check(self, data, name, *, stock_image=False):
        if not stock_image:
            check_media(data, name)
        raw = data.lower()
        # Normalize both endian orders of wide ASCII, including unaligned fields.
        narrow = raw.replace(b"\0", b"")
        check_shares(raw, name)
        normal = narrow.replace(b"\\", b"/")
        if any(marker in normal for marker in (b"%2f", b"%5c", b"%25", b"%40")):
            for _ in range(2):
                if b"%40" in normal:
                    check_emails(unquote_to_bytes(normal.replace(b"@", b" ")).lower(), name)
                normal = unquote_to_bytes(normal).lower().replace(b"\\", b"/")
        if any(token in normal for token in self.literals):
            reject("local identifier", name)
        if self.account and any(k in normal for k in (b"user", b"author", b"owner", b"createdby", b"loginname")):
            if self.account.search(normal):
                reject("local account field", name)
        paths = normal
        if PurePosixPath(name).name.casefold() == "pinewater-wasm-shipping.js":
            # Emscripten 6.0.10 libwasi sets a virtual HOME in its JS runtime.
            # Match the complete stock environment fragment, never a prefix.
            virtual = (b'user:"web_user",logname:"web_user",path:"/",pwd:"/",home:"/home'
                       b'/web_user",lang:lang,_:getexecutablename()')
            paths = paths.replace(virtual, b"")
        if PROFILE.search(paths):
            reject("profile path", name)
        if b"s-1-5-21-" in normal and SID.search(normal):
            reject("account identifier", name)
        if (b"desktop-" in normal or b"laptop-" in normal) and MACHINE.search(normal):
            reject("machine name", name)
        if any(p in normal for p in (b"ghp_", b"ghs_", b"gho_", b"ghu_", b"ghr_",
                                     b"github_pat_", b"private key")) and SECRET.search(normal):
            reject("credential", name)
        if (b"akia" in normal or b"asia" in normal) and ACCESS_KEY.search(data.replace(b"\0", b"")):
            reject("credential", name)
        check_emails(raw, name)

    def filename(self, name):
        self.check(name.encode("utf-8"), name)
        parts = name.casefold().split("/")
        if "\\" in name or ":" in name or any(p in ("", ".", "..") or p.endswith((" ", ".")) for p in parts):
            reject("ambiguous or unsafe path", name)
        if PRIVATE_DIRS.intersection(parts) or PurePosixPath(parts[-1]).suffix in PRIVATE_FILES:
            reject("private build output", name)
        if PurePosixPath(parts[-1]).suffix in ARCHIVES:
            reject("nested archive", name)

    def stream(self, source, name, copy=None, *, stock_image=False):
        tail = b""
        while chunk := source.read(BLOCK):
            if not tail and chunk.startswith((b"PK\x03\x04", b"PK\x05\x06", b"Rar!\x1a", b"7z\xbc\xaf")):
                reject("nested archive", name)
            current = tail + chunk
            self.check(current, name, stock_image=stock_image)
            if copy:
                copy.write(chunk)
            tail = current[-OVERLAP:]


def files(root):
    if (root.is_symlink() or not root.exists()
            or getattr(root.lstat(), "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT):
        reject("unavailable or linked input")
    if root.is_file():
        yield root.name, root
        return

    def fail(error):
        reject("unreadable directory")

    for folder, dirs, names in os.walk(root, onerror=fail):
        for member in dirs + names:
            path = Path(folder) / member
            info = path.lstat()
            if path.is_symlink() or getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
                reject("linked entry")
            if stat.S_ISREG(info.st_mode):
                yield path.relative_to(root).as_posix(), path
            elif not stat.S_ISDIR(info.st_mode):
                reject("unsupported entry")


DRIVE = re.compile(rb":[\\/]|:\0[\\/]\0")
PATH = re.compile(rb"[a-z]:/[a-z0-9_ +#$@.()~-][a-z0-9_ +#$@.,:%\[\]()/~-]{2,1020}")


def embedded_paths(binary):
    # Defer the tail until the next block so a string split at a read boundary
    # compares as a whole, regardless of its offset in either executable.
    tail = b""
    with binary.open("rb") as stream:
        while True:
            chunk = stream.read(2 * 1024 * 1024)
            data = tail + chunk.lower()
            end = max(0, len(data) - 2048) if chunk else len(data)
            for marker in DRIVE.finditer(data):
                width = len(marker[0]) // 2
                start = marker.start() - width
                if start < 0 or start >= end or not ord("a") <= data[start] <= ord("z"):
                    continue
                if width == 2 and data[start+1] != 0:
                    continue
                text = data[start:start+1024*width:width].replace(b"\\\\", b"\\").replace(b"\\", b"/")
                if match := PATH.match(text):
                    yield match[0]
            if not chunk:
                break
            tail = data[end:]


def check_zip_headers(path, bundle):
    """ZIP readers expose central metadata but can skip extra bytes at each local header."""
    with path.open("rb") as stream:
        if bundle.comment or not bundle.infolist():
            reject("archive comment or empty archive")
        for info in bundle.infolist():
            if (info.is_dir() or info.orig_filename != info.filename or info.extra or info.comment
                    or info.date_time != (1980, 1, 1, 0, 0, 0) or info.create_system != 0
                    or info.flag_bits & ~0x800 or stat.S_ISLNK(info.external_attr >> 16)
                    or info.compress_type not in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED)):
                reject("unexpected ZIP metadata", info.filename)
            header = info.FileHeader()
            if stream.tell() != info.header_offset or stream.read(len(header)) != header:
                reject("unexpected local ZIP header", info.filename)
            stream.seek(info.compress_size, os.SEEK_CUR)
        if stream.tell() != bundle.start_dir:
            reject("unexpected data before ZIP index")
        stream.seek(-22, os.SEEK_END)
        if stream.read(4) != b"PK\x05\x06":
            reject("unexpected ZIP trailer")


def check_archive(path, policy=None, unreal_pak=None):
    policy = policy or Policy()
    policy.check(path.name.encode("utf-8"), path.name)
    seen = set()
    with zipfile.ZipFile(path) as bundle, tempfile.TemporaryDirectory() as work:
        check_zip_headers(path, bundle)
        containers = []
        for info in bundle.infolist():
            name = info.filename
            policy.filename(name)
            if name.casefold() in seen:
                reject("duplicate ZIP entry", name)
            seen.add(name.casefold())
            member = PurePosixPath(name)
            with bundle.open(info) as source:
                if member.suffix.casefold() in CONTAINERS:
                    if not unreal_pak:
                        reject("UnrealPak required for cooked data")
                    target = Path(work) / member.name
                    with target.open("xb") as out:
                        policy.stream(source, name, out)
                    containers.append(target)
                else:
                    policy.stream(source, name)
        if containers:
            check_containers(containers, policy, unreal_pak, files)
    return len(seen)


def check_path(path, policy=None, unreal_pak=None):
    if path.is_symlink() or getattr(path.lstat(), "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
        reject("linked input")
    policy = policy or Policy()
    policy.check(path.name.encode("utf-8"), path.name)
    if path.is_file() and path.suffix.casefold() == ".zip":
        return check_archive(path, policy, unreal_pak)
    containers = []
    count = 0
    for name, file in files(path):
        policy.filename(name)
        with file.open("rb") as source:
            policy.stream(source, name)
        if file.suffix.casefold() in CONTAINERS:
            containers.append(file)
        count += 1
    if not count:
        reject("empty input")
    if containers:
        check_containers(containers, policy, unreal_pak, files)
    return count


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("targets", nargs="+", type=Path)
    parser.add_argument("--unreal-pak", type=Path, help="UnrealPak.exe from the matching engine for cooked containers")
    args = parser.parse_args()
    try:
        policy = Policy()
        for index, target in enumerate(args.targets, 1):
            n = check_path(target, policy, args.unreal_pak)
            print(f"Release check passed for input {index} ({n} files)")
    except (Rejected, ContainerError) as error:
        print(f"Release check failed. {error}", file=sys.stderr)
        return 1
    except Exception as error:
        print(f"Release check incomplete. {type(error).__name__}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
