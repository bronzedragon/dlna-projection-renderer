#!/usr/bin/env bash
# Build a candidate Debian package, never install or activate it.
source "$(dirname -- "$0")/common.sh"
as_operator
[[ $# -eq 1 ]] || die "Usage: scripts/package.sh VERSION"
version="$1"; version_ok "$version"
jobs="${BUILD_JOBS:-2}"
[[ "$jobs" =~ ^[1-9][0-9]*$ ]] || die "BUILD_JOBS must be a positive integer"
for cmd in git tar dpkg-buildpackage dpkg-checkbuilddeps dpkg-parsechangelog dpkg-deb dpkg sha256sum python3; do require "$cmd"; done
[[ -f "$ROOT/debian/control" && -f "$ROOT/debian/changelog" && -x "$ROOT/debian/rules" ]] ||
    die "DEV-04b: adapted debian/ source must be imported first; see docs/PACKAGING.md"
[[ -z "$(git -C "$ROOT" status --porcelain)" ]] || die "Commit or stash changes before packaging"
commit="$(git -C "$ROOT" rev-parse HEAD)"
out="$ROOT/build/packages/$version"
mkdir -p "$ROOT/build/packages"
mkdir "$out" || die "Package output already exists; preserve or move it before rebuilding"
mkdir "$out/source"
git -C "$ROOT" archive "$commit" | tar -x -C "$out/source"
(
    cd "$out/source"
    export GIT_CEILING_DIRECTORIES="$out"
    source_name="$(dpkg-parsechangelog -SSource)"
    debversion="$(dpkg-parsechangelog -SVersion)"
    [[ "$source_name" == dlna-projection-renderer ]] || die "Unexpected Debian source name"
    upstream="${version#v}"
    [[ "$debversion" == "$upstream"-* ]] || die "Debian changelog does not match requested version"
    dpkg-checkbuilddeps
    dpkg-buildpackage -b -us -uc -j"$jobs"
) 2>&1 | tee "$out/package.log"
# Inspect the result without installing. Refuse stock names, unexpected paths,
# maintainer scripts, or a missing executable. Debug packages are not deployed.
python3 - "$out" "$version" <<'PY'
import pathlib, subprocess, sys, tarfile
out = pathlib.Path(sys.argv[1])
expected_version = sys.argv[2][1:]
arch = subprocess.check_output(["dpkg", "--print-architecture"], text=True).strip()
packages = list(out.glob("*.deb"))
primary = []
def field(p, name):
    return subprocess.check_output(["dpkg-deb", "-f", str(p), name], text=True).strip()
for p in packages:
    name = field(p, "Package")
    if name not in {"dlna-projection-renderer", "dlna-projection-renderer-dbgsym"}:
        raise SystemExit("FAIL: unexpected package name " + name)
    if not field(p, "Version").startswith(expected_version + "-") or field(p, "Architecture") != arch:
        raise SystemExit("FAIL: unexpected version or architecture")
    if name == "dlna-projection-renderer":
        primary.append(p)
if len(primary) != 1:
    raise SystemExit("FAIL: expected exactly one renderer package")
p = primary[0]
for name in ("Conflicts", "Replaces", "Breaks", "Provides"):
    if field(p, name):
        raise SystemExit("FAIL: unexpected package relationship " + name)
with subprocess.Popen(["dpkg-deb", "--ctrl-tarfile", str(p)], stdout=subprocess.PIPE) as proc:
    with tarfile.open(fileobj=proc.stdout, mode="r|*") as archive:
        for member in archive:
            if pathlib.PurePosixPath(member.name).name in {"preinst", "postinst", "prerm", "postrm", "config", "triggers", "conffiles"}:
                raise SystemExit("FAIL: package contains lifecycle hooks")
    if proc.wait():
        raise SystemExit("FAIL: cannot inspect control archive")
allowed = ("usr/lib/dlna-projection-renderer/", "usr/share/dlna-projection-renderer/", "usr/share/doc/dlna-projection-renderer/")
executable = False
with subprocess.Popen(["dpkg-deb", "--fsys-tarfile", str(p)], stdout=subprocess.PIPE) as proc:
    with tarfile.open(fileobj=proc.stdout, mode="r|*") as archive:
        for member in archive:
            path = member.name.removeprefix("./").rstrip("/")
            if member.isdir():
                if path in {"", ".", "usr", "usr/lib", "usr/share", "usr/share/doc"} or any(path == a.rstrip("/") or path.startswith(a) for a in allowed):
                    continue
                raise SystemExit("FAIL: unexpected directory " + path)
            if not any(path.startswith(a) for a in allowed) or ".." in pathlib.PurePosixPath(path).parts or not member.isfile():
                raise SystemExit("FAIL: unexpected payload " + path)
            if path == "usr/lib/dlna-projection-renderer/gmediarender" and member.mode & 0o111:
                executable = True
    if proc.wait():
        raise SystemExit("FAIL: cannot inspect data archive")
if not executable:
    raise SystemExit("FAIL: private renderer executable missing")
print("PASS: package identity, private paths, executable and absence of lifecycle hooks")
PY
(
    cd "$out"
    sha256sum -- *.deb > SHA256SUMS
    printf 'version=%s\ncommit=%s\narchitecture=%s\n' "$version" "$commit" "$(dpkg --print-architecture)" > manifest.txt
    sha256sum -c SHA256SUMS
)
printf 'PASS: package candidate %s built; no installation or service changes performed\n' "$version"
