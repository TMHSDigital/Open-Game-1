"""Public-repo secrets scanner: regex rules over text, plus image metadata and OCR sidecars."""
from __future__ import annotations

import hashlib
import io
import os
import re
import subprocess
import sys
import warnings
from dataclasses import dataclass
from pathlib import Path

from og.repo import RepoError, repo_root


def _repo_root() -> Path:
    return repo_root(project=False)  # the scan works on any repository's staged files


IMAGE_SUFFIXES = {".png", ".jpg", ".jpeg", ".webp", ".gif", ".bmp", ".tif", ".tiff"}
# Binary asset formats (LFS-tracked, see .gitattributes). Their compressed bytes match the loose
# email pattern by chance, so the private-email rule is skipped for them; every other rule still
# runs on their decoded bytes.
BINARY_ASSET_SUFFIXES = {".uasset", ".umap", ".blend", ".fbx", ".glb", ".wav", ".ogg", ".psd",
                         ".exr", ".tga"}
# A line containing this marker is not reported, but only in the files that hold deliberate fake
# fixtures (PRAGMA_PATHS). Anywhere else the marker is ignored, so a real finding in a doc, a
# devlog or a release note cannot be cleared by appending a comment.
PRAGMA = "og-secrets: allow"
PRAGMA_PATHS = ("tools/tests/", "tools/og/secrets.py", "tools/steam/test-release.ps1",
                "tools/steam/fake-steamcmd.ps1")
# Keys whose local values (process environment or the gitignored .env) are searched for verbatim.
LOCAL_VALUE_KEYS = ("STEAM_APPID", "STEAM_DEPOT_WIN", "STEAM_BUILD_ACCOUNT")
EXCERPT_MAX = 120

# The local part is bounded (64 is the limit in the mail standard): without the bound a long
# unbroken token with no @ makes the search quadratic.
EMAIL_RE = re.compile(r"(?P<s>[A-Za-z0-9._%+-]{1,64}@[A-Za-z0-9-]+(?:\.[A-Za-z0-9-]+)*\.[A-Za-z]{2,})")
ALLOWED_EMAILS = (
    re.compile(r"@users\.noreply\.github\.com$", re.I),
    re.compile(r"^noreply@anthropic\.com$", re.I),
    re.compile(r"^noreply@github\.com$", re.I),  # the committer of merges made on github.com
    re.compile(r"@example\.(com|org|net)$", re.I),
)

# (rule, regex). The named group "s" is the secret span that gets redacted.
RULES = [
    ("steam-api-key",
     re.compile(r"STEAM_API_KEY\s*[=:]\s*[\"']?(?P<s>[0-9A-Fa-f]{32})\b")),
    ("steam-id",
     re.compile(r"STEAM_(?:APPID|DEPOT\w*)[\"']?\s*[=:]\s*[\"']?(?P<s>(?!480\b)\d{4,})")),
    ("steam-id",
     re.compile(r"[\"'](?:appid|depotid)[\"']\s+[\"'](?P<s>(?!480[\"'])\d{4,})[\"']", re.I)),
    ("steam-id",
     re.compile(r"steam.{0,40}?app\s*id\D{0,6}(?P<s>\d{5,})", re.I)),
    # Forms the IDs take outside an assignment: store and partner URLs, steam:// links and
    # lines copied from steamcmd output. 480 (Spacewar, the public test app) is never a secret.
    ("steam-id",
     re.compile(r"(?:store\.steampowered\.com|steamcommunity\.com|steamdb\.info)/app/"
                r"(?P<s>(?!480\b)\d{3,})", re.I)),
    ("steam-id",
     re.compile(r"partner\.steamgames\.com/\S*?(?P<s>\d{4,})", re.I)),
    ("steam-id",
     re.compile(r"steam://\w+/(?P<s>(?!480\b)\d{3,})", re.I)),
    ("steam-id",
     re.compile(r"\b(?:app|depot)\s*_?\s*id\b\W{0,6}(?P<s>(?!480\b)\d{4,})", re.I)),
    ("steam-id",
     re.compile(r"\bdepot\s+(?P<s>\d{4,})\b", re.I)),
    ("steam-id",
     re.compile(r"\[U:1:(?P<s>\d+)\]")),
    # The same account as a 64-bit SteamID (17 digits, all individual accounts start 7656119).
    ("steam-id",
     re.compile(r"(?<!\d)(?P<s>7656119\d{10})(?!\d)")),
    ("steam-build-account",
     re.compile(r"STEAM_BUILD_ACCOUNT[\"']?\s*[=:][ \t]*[\"']?(?P<s>[A-Za-z0-9_.@-]+)")),
    ("steam-build-account",
     re.compile(r"Logging in user '(?P<s>[^'<$\[][^']*)'")),  # og-secrets: allow
    ("steam-build-account",
     re.compile(r"\+login\s+(?P<s>(?!anonymous\b)[A-Za-z0-9_.@-]+)")),
    ("steam-cookie",
     re.compile(r"(?:steamLoginSecure|steamMachineAuth\w*)\s*[=:]\s*(?P<s>\S+)")),
    ("github-token",
     re.compile(r"\b(?P<s>gh[pousr]_[A-Za-z0-9]{36,})")),
    ("github-token",
     re.compile(r"\b(?P<s>github_pat_[A-Za-z0-9_]{20,})")),
    ("private-key",
     re.compile(r"(?P<s>-----BEGIN [A-Z ]*PRIVATE KEY(?: BLOCK)?-----)")),
    ("aws-access-key",
     re.compile(r"\b(?P<s>AKIA[0-9A-Z]{16})\b")),
    # A Steam Web API key in a request URL (api.steampowered.com/...?key=...).
    ("steam-api-key",
     re.compile(r"[?&]key=(?P<s>[0-9A-Fa-f]{32})\b")),
    # Keys for services the tooling around this project uses or may use.
    ("ai-api-key",
     # At least one digit: a long kebab-case name that starts with "sk-" is not a key.
     re.compile(r"(?<![A-Za-z0-9_-])(?P<s>sk-(?:ant-|proj-|svcacct-|admin-)?"
                r"(?=[A-Za-z_-]{0,200}\d)[A-Za-z0-9_-]{32,})")),
    ("huggingface-token",
     re.compile(r"(?<![A-Za-z0-9_])(?P<s>hf_[A-Za-z0-9]{30,})")),
    ("slack-token",
     re.compile(r"\b(?P<s>xox[abposr]-[A-Za-z0-9-]{10,})")),
    ("webhook-url",
     re.compile(r"(?P<s>hooks\.slack\.com/(?:services|workflows|triggers)/[A-Za-z0-9/_-]{20,}"
                r"|discord(?:app)?\.com/api/webhooks/\d+/[A-Za-z0-9_-]{20,})", re.I)),
    ("google-api-key",
     re.compile(r"\b(?P<s>AIza[0-9A-Za-z_-]{35})")),
    ("stripe-key",
     re.compile(r"\b(?P<s>(?:sk|rk)_live_[0-9A-Za-z]{20,})")),
    ("npm-token",
     re.compile(r"\b(?P<s>npm_[A-Za-z0-9]{36})\b")),
    ("valve-confidential",
     re.compile(r"(?P<s>Valve\s+Confidential)", re.I)),
]


@dataclass(frozen=True)
class Finding:
    path: str
    line: int
    rule: str
    excerpt_redacted: str


def _mask(secret: str) -> str:
    return secret[:2] + "***" if len(secret) > 4 else "***"


_local_rx: list | None = None


def parse_env(text: str) -> dict[str, str]:
    """KEY=value pairs from .env text, as a shell or dotenv loader reads them: `export KEY=v`,
    quoted values, and an unquoted value's trailing ` # comment` (dropped)."""
    out: dict[str, str] = {}
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("export ") or line.startswith("export\t"):
            line = line[7:].lstrip()
        key, sep, val = line.partition("=")
        key, val = key.strip(), val.strip()
        if not sep or not key:
            continue
        if val[:1] in ("'", '"') and val[0] in val[1:]:
            val = val[1:val.index(val[0], 1)]
        else:
            val = re.split(r"\s+#", val, maxsplit=1)[0].strip()
        out[key] = val
    return out


def _env_files() -> list[Path]:
    """The .env files that may hold this machine's values: the current worktree's, then the
    main checkout's. .env is gitignored, so a linked worktree (git worktree add) has none of its
    own; without the second one the local-value rule would quietly have nothing to look for."""
    files: list[Path] = []
    try:
        files.append(_repo_root() / ".env")
        r = subprocess.run(["git", "rev-parse", "--path-format=absolute", "--git-common-dir"],
                           capture_output=True, text=True, encoding="utf-8")
        common = Path(r.stdout.strip()) if r.returncode == 0 and r.stdout.strip() else None
        if common is not None and common.name == ".git":
            main = common.parent / ".env"
            if main.resolve() != files[0].resolve():
                files.append(main)
    except (OSError, subprocess.SubprocessError, RepoError):
        pass  # not inside a repository
    return files


def _local_values() -> list[str]:
    values = [os.environ.get(k, "") for k in LOCAL_VALUE_KEYS]
    for env in _env_files():
        try:
            pairs = parse_env(env.read_text("utf-8", "replace"))
        except OSError:
            continue  # no .env there
        values += [pairs.get(k, "") for k in LOCAL_VALUE_KEYS]
    return list(dict.fromkeys(v for v in values if len(v) >= 4 and v != "480"))


def _local_value_rules() -> list:
    """Regexes for this machine's own Steam values (LOCAL_VALUE_KEYS), read from the process
    environment and from the gitignored .env files (_env_files). They catch the real values in
    any form, where the pattern rules can only guess at shapes. Values are never printed. Empty
    on a machine without them (CI)."""
    global _local_rx
    if _local_rx is None:
        _local_rx = [re.compile(r"(?<![A-Za-z0-9])(?P<s>" + re.escape(v) + r")(?![A-Za-z0-9])")
                     for v in _local_values()]
    return _local_rx


_home_rx: "re.Pattern | None" = None


def _account_name() -> str:
    """This machine's account name, as it appears in its home folder's path."""
    try:
        return Path.home().name
    except (RuntimeError, OSError):
        return os.environ.get("USERNAME") or os.environ.get("USER") or ""


def _home_path_rule():
    """A home folder path naming this machine's own account (C:\\Users\\<name>, /home/<name>,
    /Users/<name>): a tool that writes the path of a temp or working file into an asset (an FBX
    records the .blend it came from) publishes the account name. Only this account: a third-party
    asset carries its author's paths, which name nobody here."""
    global _home_rx
    if _home_rx is None:
        name = _account_name()
        _home_rx = (re.compile(r"(?:[\\/](?:Users|home)[\\/]+)(?P<s>" + re.escape(name) + r")(?![A-Za-z0-9_.-])", re.I)
                    if len(name) >= 3 else False)
    return _home_rx or None


def _spans(line: str, emails: bool = True):
    """Yield (rule, start, end) for every secret span on a line."""
    for rule, rx in RULES:
        for m in rx.finditer(line):
            yield rule, m.start("s"), m.end("s")
    for rx in _local_value_rules():
        for m in rx.finditer(line):
            yield "steam-local-value", m.start("s"), m.end("s")
    home = _home_path_rule()
    if home is not None:
        for m in home.finditer(line):
            yield "home-path", m.start("s"), m.end("s")
    if not emails:
        return
    for m in EMAIL_RE.finditer(line):
        if not any(a.search(m.group("s")) for a in ALLOWED_EMAILS):
            yield "private-email", m.start("s"), m.end("s")


def _redact(line: str, spans) -> str:
    out, pos = [], 0
    for start, end in sorted({(s, e) for _, s, e in spans}):
        if start < pos:
            continue
        out.append(line[pos:start])
        out.append(_mask(line[start:end]))
        pos = end
    out.append(line[pos:])
    text = "".join(out).strip()
    return text if len(text) <= EXCERPT_MAX else text[:EXCERPT_MAX] + "..."


suppressed_lines = 0  # lines the pragma silenced in this process; `run` reports the count


_pragma_root: Path | None = None


def _pragma_applies(path: str) -> bool:
    """True for the fixture files (PRAGMA_PATHS), by their path from the repository root. A
    path that merely contains one of them (docs/tools/tests/x.md) is not a fixture file. A
    relative path is taken from the working directory, as the command line gives it (index paths
    are passed already joined to the repository root), and then from the repository root."""
    global _pragma_root
    if str(path) == "selftest":
        return True
    try:
        if _pragma_root is None:
            _pragma_root = _repo_root().resolve()
        p = Path(path).resolve().relative_to(_pragma_root)
    except (ValueError, OSError, subprocess.SubprocessError, RepoError):
        return False  # outside the repository: not one of its fixture files
    posix = p.as_posix()
    return any(posix.startswith(f) if f.endswith("/") else posix == f for f in PRAGMA_PATHS)


def scan_text(text: str, path: str, emails: bool = True,
              pragma_path: str | Path | None = None) -> list[Finding]:
    """Findings for text reported under path. pragma_path, when given, is the file's real
    location for the pragma check (an index path joined to the repository root)."""
    global suppressed_lines
    findings = []
    pragma_ok = _pragma_applies(path if pragma_path is None else pragma_path)
    for lineno, line in enumerate(text.splitlines(), 1):
        spans = list(_spans(line, emails))
        if not spans:
            continue
        if pragma_ok and PRAGMA in line:
            suppressed_lines += 1
            continue
        excerpt = _redact(line, spans)
        for rule in dict.fromkeys(r for r, _, _ in spans):
            findings.append(Finding(path, lineno, rule, excerpt))
    return findings


def _image_metadata_findings(data: bytes, path: str) -> list[Finding]:
    """Scan EXIF/XMP/text-chunk metadata. Fails closed on real errors."""
    try:
        from PIL import Image
    except ImportError:
        return [Finding(path, 0, "unscannable-image", "Pillow is not installed")]
    pieces: dict[str, None] = {}  # ordered, and each value once

    def collect(im) -> None:
        for value in list(im.info.values()) + list(im.getexif().values()):
            if isinstance(value, bytes):
                value = value.decode("utf-8", "replace")
            if isinstance(value, str):
                pieces[value] = None

    try:
        with warnings.catch_warnings():
            warnings.simplefilter("error", Image.DecompressionBombWarning)
            with Image.open(io.BytesIO(data)) as im:
                im.load()  # fully decode: detects truncated/corrupt files
                # Metadata stored after the pixel data (PNG text chunks written after IDAT) is
                # only read by the decode, so it is collected here as well as from a fresh open.
                collect(im)
            with Image.open(io.BytesIO(data)) as im:
                collect(im)
    except Image.UnidentifiedImageError:
        return []  # genuinely not an image; nothing to read
    except Exception as exc:
        return [Finding(path, 0, "unscannable-image", type(exc).__name__)]
    return scan_text("\n".join(pieces), path) if pieces else []


def ocr_sidecars(media: Path) -> list[Path]:
    """The OCR text files a media file may have next to it: <stem>.ocr.txt and <name>.ocr.txt
    (x.ocr.txt and x.png.ocr.txt). Not checked for existence."""
    media = Path(media)
    return list(dict.fromkeys((media.with_suffix(".ocr.txt"), media.with_name(media.name + ".ocr.txt"))))


def scan_image(path: Path) -> list[Finding]:
    """Check image metadata and its sidecar OCR text files (ocr_sidecars)."""
    path = Path(path)
    findings = _image_metadata_findings(path.read_bytes(), str(path))
    for sidecar in ocr_sidecars(path):
        if sidecar.is_file():
            findings += scan_text(sidecar.read_text("utf-8", "replace"), str(path))
    return findings


def _decode(data: bytes) -> str:
    """Decode text, handling UTF-16 (BOM or NUL pattern); strip stray NULs from binaries."""
    if data.startswith((b"\xff\xfe", b"\xfe\xff")):
        return data.decode("utf-16", "replace")
    if b"\0" in data:
        # Counted with bytes.count on slices (C speed), not a Python loop over every byte:
        # large binary assets go through here on every commit.
        even = data[0::2].count(0)
        odd = data[1::2].count(0)
        nulls = even + odd
        if nulls > len(data) // 4:
            if odd >= 0.9 * nulls:
                return data.decode("utf-16-le", "replace")
            if even >= 0.9 * nulls:
                return data.decode("utf-16-be", "replace")
        data = data.replace(b"\0", b"")
    return data.decode("utf-8", "replace")


ARCHIVE_MAX_BYTES = 256 * 1024 * 1024  # all members of one archive, decompressed
ARCHIVE_MAX_MEMBERS = 20_000
ARCHIVE_MAX_DEPTH = 4  # archives inside archives
_ZIP_MAGIC = (b"PK\x03\x04", b"PK\x05\x06")
_STREAM_SUFFIXES = {".gz": "", ".tgz": ".tar", ".bz2": "", ".tbz2": ".tar", ".xz": "", ".txz": ".tar"}
# Formats the standard library cannot open. A file in one of them is a finding, not a pass,
# except a binary asset that stores itself compressed (a .blend saved with compression).
_OPAQUE_MAGIC = {b"7z\xbc\xaf\x27\x1c": "7z", b"Rar!\x1a\x07": "rar", b"\x28\xb5\x2f\xfd": "zstd",
                 b"MSCF": "cab"}


class _ArchiveError(Exception):
    pass


def _bounded_read(stream, budget: list[int]) -> bytes:
    """Read a whole member, counting it against the archive's byte budget (a one-item list)."""
    data = stream.read(budget[0] + 1)
    if len(data) > budget[0]:
        raise _ArchiveError(f"more than {ARCHIVE_MAX_BYTES // (1024 * 1024)} MiB decompressed")
    budget[0] -= len(data)
    return data


def _inner_name(path: str) -> str:
    """The name a compressed stream's content goes by: x.png.gz holds x.png, x.tgz a tar."""
    p = Path(path)
    suffix = p.suffix.lower()
    if suffix in _STREAM_SUFFIXES:
        return p.with_suffix(_STREAM_SUFFIXES[suffix]).as_posix()
    return path  # a binary asset stored compressed keeps its own name (and its rules)


def _archive_findings(path: str, data: bytes, depth: int, budget: list[int]) -> list[Finding] | None:
    """Scan an archive's member names and content, or None when data is not an archive. A zip
    (and docx, xlsx, jar, nupkg), a tar, and gzip, bzip2 or xz streams are opened; another archive
    format, an encrypted member, a corrupt archive or one over the limits is a finding: its
    content could not be read, so it must not pass as clean."""
    import bz2
    import gzip
    import lzma
    import tarfile
    import zipfile

    def unscannable(why: str) -> list[Finding]:
        return [Finding(path, 0, "unscannable-archive", why[:EXCERPT_MAX])]

    head = data[:8]
    binary_asset = Path(path).suffix.lower() in BINARY_ASSET_SUFFIXES
    for magic, kind in _OPAQUE_MAGIC.items():
        if head.startswith(magic):
            return None if binary_asset else unscannable(f"{kind} archive cannot be opened")
    is_tar = data[257:262] == b"ustar"
    stream = ((lambda b: gzip.GzipFile(fileobj=b)) if head.startswith(b"\x1f\x8b") else
              bz2.BZ2File if head.startswith(b"BZh") and Path(path).suffix.lower() in
              (".bz2", ".tbz2") else
              lzma.LZMAFile if head.startswith(b"\xfd7zXZ\x00") else None)
    if not (head.startswith(_ZIP_MAGIC) or is_tar or stream):
        return None
    if depth >= ARCHIVE_MAX_DEPTH:
        return unscannable(f"archives nested deeper than {ARCHIVE_MAX_DEPTH}")
    findings: list[Finding] = []
    try:
        if stream is not None:
            with stream(io.BytesIO(data)) as s:
                inner = _bounded_read(s, budget)
            name = _inner_name(path)
            return _scan_blob(path if name == path else f"{path}!{Path(name).name}", inner,
                              _depth=depth + 1, _budget=budget)
        if head.startswith(_ZIP_MAGIC):
            with zipfile.ZipFile(io.BytesIO(data)) as zf:
                infos = zf.infolist()
                if len(infos) > ARCHIVE_MAX_MEMBERS:
                    return unscannable(f"more than {ARCHIVE_MAX_MEMBERS} members")
                for info in infos:
                    member = f"{path}!{info.filename}"
                    findings += scan_text(info.filename, member)
                    if info.is_dir():
                        continue
                    if info.flag_bits & 0x1:
                        findings += [Finding(member, 0, "unscannable-archive", "encrypted member")]
                        continue
                    with zf.open(info) as f:
                        content = _bounded_read(f, budget)
                    findings += _scan_blob(member, content, _depth=depth + 1, _budget=budget)
            return findings
        with tarfile.open(fileobj=io.BytesIO(data), mode="r:") as tf:
            for n, info in enumerate(tf):
                if n >= ARCHIVE_MAX_MEMBERS:
                    return unscannable(f"more than {ARCHIVE_MAX_MEMBERS} members")
                member = f"{path}!{info.name}"
                findings += scan_text(info.name, member)
                if info.issym() or info.islnk():
                    findings += scan_text(info.linkname, member)
                if not info.isfile():
                    continue
                f = tf.extractfile(info)
                if f is not None:
                    findings += _scan_blob(member, _bounded_read(f, budget),
                                           _depth=depth + 1, _budget=budget)
        return findings
    except _ArchiveError as exc:
        return unscannable(str(exc))
    except (zipfile.BadZipFile, tarfile.TarError, OSError, EOFError, lzma.LZMAError,
            NotImplementedError, RuntimeError, ValueError) as exc:
        if binary_asset and not head.startswith(_ZIP_MAGIC):
            return None  # an asset whose bytes merely start like a stream: read it as it is
        return unscannable(f"cannot read archive: {type(exc).__name__}")


def _scan_blob(path: str, data: bytes, pragma_path: str | Path | None = None, *,
               _depth: int = 0, _budget: list[int] | None = None) -> list[Finding]:
    if Path(path).suffix.lower() in IMAGE_SUFFIXES:
        return _image_metadata_findings(data, path)
    archive = _archive_findings(path, data, _depth,
                                _budget if _budget is not None else [ARCHIVE_MAX_BYTES])
    if archive is not None:
        return archive
    binary_asset = Path(path).suffix.lower() in BINARY_ASSET_SUFFIXES
    return scan_text(_decode(data), path, emails=not binary_asset, pragma_path=pragma_path)


def scan_paths(paths: list[Path]) -> list[Finding]:
    """Scan files; a directory is walked recursively (skipping .git). A path that does not
    exist is a finding: a scan that read nothing must not look like a clean scan."""
    findings: list[Finding] = []
    for p in map(Path, paths):
        if p.is_dir():
            files = sorted(f for f in p.rglob("*") if f.is_file() and ".git" not in f.parts)
        elif p.is_file():
            files = [p]
        else:
            findings.append(Finding(str(p), 0, "unscannable-path", "path does not exist"))
            continue
        for f in files:
            if f.suffix.lower() in IMAGE_SUFFIXES:
                findings += scan_image(f)
            else:
                findings += _scan_blob(str(f), f.read_bytes())
    return findings


LFS_POINTER = b"version https://git-lfs.github.com/spec"


def _resolve_lfs(name: str, pointer: bytes, root: Path):
    """Return (data, None) for the verified real content, or (None, Finding) on failure."""
    def fail(why: str):
        return None, Finding(name, 0, "unscannable-lfs", why)

    fields = dict(line.split(" ", 1) for line in
                  pointer.decode("utf-8", "replace").splitlines() if " " in line)
    oid = fields.get("oid", "")
    size = fields.get("size", "")
    if not oid.startswith("sha256:") or not size.isdigit():
        return fail("malformed LFS pointer")
    real = root / name
    if not real.is_file():
        return fail("LFS content missing from working tree")
    data = real.read_bytes()
    if len(data) != int(size) or hashlib.sha256(data).hexdigest() != oid[7:]:
        return fail("working tree file does not match LFS pointer")
    return data, None


def _index_blob(name: str, root: Path):
    """Return (data, None) for the index content of name, or (None, Finding) when unreadable."""
    r = subprocess.run(["git", "show", ":" + name], capture_output=True, cwd=root)
    if r.returncode != 0:
        why = r.stderr.decode("utf-8", "replace").strip().splitlines()
        return None, Finding(name, 0, "unscannable-blob",
                             (why[0] if why else f"git show exit {r.returncode}")[:EXCERPT_MAX])
    return r.stdout, None


def _index_blobs(names: list[str], root: Path) -> dict[str, bytes | None]:
    """Index content of many paths from one `git cat-file --batch` process, instead of one
    `git show` per file. A path maps to None when the index has no such blob. Paths that
    cannot be sent on one line are left out, and so is everything if git fails: the caller
    then asks for those one at a time, which also produces the error finding."""
    ok = [n for n in dict.fromkeys(names) if "\n" not in n]
    if not ok:
        return {}
    try:
        r = subprocess.run(["git", "cat-file", "--batch"], cwd=root, capture_output=True,
                           input="".join(f":{n}\n" for n in ok).encode("utf-8"))
    except OSError:
        return {}
    if r.returncode != 0:
        return {}
    out, pos, blobs = r.stdout, 0, {}
    for name in ok:
        eol = out.find(b"\n", pos)
        if eol < 0:
            break
        head = out[pos:eol].split(b" ")
        pos = eol + 1
        if len(head) != 3 or not head[2].isdigit():
            blobs[name] = None  # "<name> missing" and the like
            continue
        size = int(head[2])
        blobs[name] = out[pos:pos + size]
        pos += size + 1
    return blobs


def _sidecar_names(name: str) -> list[str]:
    return [p.as_posix() for p in ocr_sidecars(Path(name))]


def _scan_index_entries(names: list[str], root: Path,
                        lfs_pointers_ok: bool = False) -> list[Finding]:
    """Scan index content for each path: LFS pointers resolve to verified working-tree
    content, images also get their OCR sidecars. Anything unreadable is a finding.

    With lfs_pointers_ok, an LFS pointer is scanned as the pointer text itself (for CI checkouts
    without LFS content; the pre-commit hook already scanned the verified content)."""
    findings: list[Finding] = []
    images = [n for n in names if Path(n).suffix.lower() in IMAGE_SUFFIXES]
    blobs = _index_blobs(names + [sc for n in images for sc in _sidecar_names(n)], root)
    for name in names:
        real = root / name  # index paths are relative to the root, whatever the working directory
        # The path itself is published too, whatever happens to the content.
        findings += scan_text(name, name, pragma_path=real)
        if blobs.get(name) is not None:
            blob, bad = blobs[name], None
        else:
            blob, bad = _index_blob(name, root)
        if bad is None and blob.startswith(LFS_POINTER):
            if lfs_pointers_ok:
                findings += scan_text(_decode(blob), name, pragma_path=real)
                continue
            blob, bad = _resolve_lfs(name, blob, root)
        if bad:
            findings.append(bad)
            continue
        findings += _scan_blob(name, blob, pragma_path=real)
        if Path(name).suffix.lower() in IMAGE_SUFFIXES:
            for sc in _sidecar_names(name):
                if sc in blobs:
                    staged = blobs[sc]
                else:  # not answered by the batch: ask git for this one path
                    r = subprocess.run(["git", "show", ":" + sc], capture_output=True, cwd=root)
                    staged = r.stdout if r.returncode == 0 else None
                if staged is not None:
                    sidecar = staged
                elif (root / sc).is_file():
                    sidecar = (root / sc).read_bytes()
                else:
                    continue
                findings += scan_text(_decode(sidecar), name, pragma_path=real)
    return findings


def scan_staged() -> list[Finding]:
    """Scan the staged (index) content, not the working tree. Paths resolve from the repo root."""
    root = _repo_root()
    out = subprocess.run(
        ["git", "diff", "--cached", "--name-only", "-z", "--no-renames",
         "--diff-filter=ACMRT"],
        capture_output=True, check=True, cwd=root).stdout.decode("utf-8")
    return _scan_index_entries(list(filter(None, out.split("\0"))), root)


def scan_tracked(lfs_pointers_ok: bool = False) -> list[Finding]:
    """Scan the index content of every tracked file (git ls-files), skipping submodules.
    Fails closed on LFS content that is missing, unless lfs_pointers_ok."""
    root = _repo_root()
    out = subprocess.run(["git", "ls-files", "-s", "-z"], capture_output=True, check=True,
                         cwd=root).stdout.decode("utf-8")
    names = []
    for entry in filter(None, out.split("\0")):
        meta, _, name = entry.partition("\t")
        if meta.split(" ")[0] == "160000":
            continue  # gitlink (submodule): no blob here
        names.append(name)
    # Unmerged paths list several stages: scan each once (dict keeps the order, in linear time).
    return _scan_index_entries(list(dict.fromkeys(names)), root, lfs_pointers_ok)


def _email_allowed(addr: str) -> bool:
    return not addr or any(a.search(addr) for a in ALLOWED_EMAILS)


def _identity_finding(where: str, who: str, addr: str) -> list[Finding]:
    if _email_allowed(addr):
        return []
    return [Finding(where, 0, "private-email",
                    f"{who} email {_mask(addr)} is not a noreply address; set user.email to "
                    "your GitHub noreply address")]


def identity_findings(revs: list[str] | None = None) -> list[Finding]:
    """The author and committer emails a commit publishes, checked against ALLOWED_EMAILS. With
    revs, those commits' identities; without, the identity the next commit will be made with.
    The address is masked in the finding, as every excerpt is."""
    root = _repo_root()
    findings: list[Finding] = []
    if revs is None:
        for who, var in (("author", "GIT_AUTHOR_IDENT"), ("committer", "GIT_COMMITTER_IDENT")):
            r = subprocess.run(["git", "var", var], capture_output=True, text=True,
                               encoding="utf-8", errors="replace", cwd=root)
            if r.returncode != 0:
                findings.append(Finding("next commit", 0, "unscannable-identity",
                                        f"git var {var} failed ({r.returncode})"))
                continue
            m = re.search(r"<([^>]*)>", r.stdout)
            findings += _identity_finding("next commit", who, m.group(1) if m else "")
        return findings
    for rev in revs:
        r = subprocess.run(["git", "log", "-1", "--format=%ae%x00%ce", "--end-of-options", rev, "--"],
                           capture_output=True, text=True, encoding="utf-8", errors="replace",
                           cwd=root)
        if r.returncode != 0:
            findings.append(Finding(f"commit {rev}", 0, "unscannable-identity",
                                    f"git log exit {r.returncode}"))
            continue
        author, _, committer = r.stdout.strip().partition("\0")
        findings += _identity_finding(f"commit {rev}", "author", author)
        findings += _identity_finding(f"commit {rev}", "committer", committer)
    return findings


_POSITIVE = {
    "steam-api-key": "STEAM_API_KEY=" + "0123456789abcdef" * 2,
    "steam-id": "STEAM_APPID=" + "1234567",  # og-secrets: allow
    "steam-build-account": "STEAM_BUILD_ACCOUNT=" + "builder",  # og-secrets: allow
    "steam-cookie": "steamLoginSecure=" + "abc123",  # og-secrets: allow
    "github-token": "ghp_" + "a" * 36,
    "ai-api-key": "ANTHROPIC_API_KEY=" + "sk-ant-" + "api03-" + "a1B2" * 10,
    "huggingface-token": "token: " + "hf_" + "aB3d" * 9,
    "slack-token": "xoxb-" + "1234567890-abcdefghij",
    "webhook-url": "https://hooks.slack.com/services/" + "T000/B000/" + "x" * 24,
    "google-api-key": "AIza" + "Sy" + "a" * 33,
    "stripe-key": "sk_live_" + "a1" * 12,
    "npm-token": "//registry.npmjs.org/:_authToken=" + "npm_" + "a1" * 18,
    "valve-confidential": "Valve " + "Confidential",
    "private-email": "someone@" + "gmail.com",
}
_NEGATIVE = ["STEAM_APPID=", "STEAM_BUILD_ACCOUNT=", "STEAM_APPID=480", "noreply@anthropic.com",
             "1+n@users.noreply.github.com", "just some ordinary text",
             "STEAM_APPID=" + "1234567  # " + PRAGMA]  # og-secrets: allow


def selftest() -> bool:
    ok = True
    for rule, sample in _POSITIVE.items():
        if rule not in {f.rule for f in scan_text(sample, "selftest")}:
            print(f"selftest FAIL: {rule} not detected", file=sys.stderr)
            ok = False
    for sample in _NEGATIVE:
        if scan_text(sample, "selftest"):
            print(f"selftest FAIL: false positive on {sample!r}", file=sys.stderr)
            ok = False
    return ok


def add_parser(sub) -> None:
    p = sub.add_parser("secrets", help="scan for secrets before they reach a public repo")
    p.add_argument("paths", nargs="*", type=Path)
    p.add_argument("--staged", action="store_true", help="scan files staged in git")
    p.add_argument("--tracked", action="store_true",
                   help="scan every tracked file (git ls-files), as committed to the index")
    p.add_argument("--lfs-pointers-ok", action="store_true",
                   help="with --tracked: accept LFS pointers without their content (CI "
                        "checkouts with lfs: false); the pointer text is still scanned")
    p.add_argument("--identity", action="store_true",
                   help="check the author and committer email the next commit will publish")
    p.add_argument("--commit-identity", action="append", default=[], metavar="REV",
                   help="check the author and committer email of this commit (repeatable)")
    p.add_argument("--selftest", action="store_true", help="run built-in samples")
    p.set_defaults(func=run)


def run(args) -> int:
    # Excerpts from binaries can hold characters a cp1252 console cannot print.
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(errors="backslashreplace")
    if args.selftest:
        if not selftest():
            return 1
        print("secrets selftest ok")
        return 0
    identity = getattr(args, "identity", False)
    commit_identity = getattr(args, "commit_identity", [])
    if not (args.paths or args.staged or args.tracked or identity or commit_identity):
        print("og secrets: nothing to scan. Give paths, --staged, --tracked, --identity or "
              "--commit-identity.", file=sys.stderr)
        return 2
    findings = scan_paths(args.paths)
    if identity:
        findings += identity_findings()
    if commit_identity:
        findings += identity_findings(commit_identity)
    if args.staged:
        findings += scan_staged()
    if args.lfs_pointers_ok and not args.tracked:
        print("--lfs-pointers-ok only applies with --tracked.", file=sys.stderr)
        return 2
    if args.tracked:
        findings += scan_tracked(lfs_pointers_ok=args.lfs_pointers_ok)
    for f in findings:
        print(f"{f.path}:{f.line}: [{f.rule}] {f.excerpt_redacted}")
    if suppressed_lines:
        print(f"{suppressed_lines} line(s) suppressed by '{PRAGMA}' in fixture files.",
              file=sys.stderr)
    if findings:
        print(f"{len(findings)} secret finding(s); commit blocked.", file=sys.stderr)
        return 1
    return 0
