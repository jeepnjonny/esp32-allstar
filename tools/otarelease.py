#!/usr/bin/env python3
"""Check that a GitHub release can pass an OTA install on an AllStar node.

The node installs whatever "latest release" GitHub returns. It fails late, after
the download starts, when the release is wrong. This check runs before the
install and names the first fault:

  - no published release (a draft does not count);
  - the newest release is a draft or a prerelease;
  - the tag is not above the running version;
  - the release has no asset named esp32-allstar.bin, or has other assets too;
  - the asset is not an app image, is for another project, or its embedded
    version is not the tag version (a stale build).

  python tools/otarelease.py --repo jeepnjonny/esp32-allstar --running 0.2.0
  python tools/otarelease.py --file build/esp32-allstar.bin --expect 0.2.1

The version comparison matches main/ota_ver.c. The image parse matches
main/ota.c: app descriptor at offset 32, version at offset 48.

Exits 0 when the release passes, 1 when it does not, 2 on a usage error.
"""
import argparse, json, os, struct, sys, urllib.error, urllib.request

ASSET_NAME = "esp32-allstar.bin"
PROJECT_NAME = "esp32-allstar"
API = "https://api.github.com"
UA = "esp32-allstar-ota-check"
IMG_MAGIC = 0xE9
DESC_MAGIC = 0xABCD5432
DESC_OFF = 32                       # esp_image_header_t (24) + esp_image_segment_header_t (8)
VERSION_OFF = DESC_OFF + 16         # esp_app_desc_t: magic, secure_version, reserv1[2]
PROJECT_OFF = DESC_OFF + 48
HEAD_BYTES = 512


def ver_cmp(a, b):
    """<0, 0, >0 like main/ota_ver.c."""
    va, ra = _nums(a or "")
    vb, rb = _nums(b or "")
    for x, y in zip(va, vb):
        if x != y:
            return -1 if x < y else 1
    if not ra and not rb:
        return 0
    if not ra:
        return 1                    # a release beats a pre-release
    if not rb:
        return -1
    return -1 if ra < rb else (1 if ra > rb else 0)


def _nums(s):
    v = [0, 0, 0]
    i = 1 if s[:1] in ("v", "V") else 0
    for k in range(3):
        if i >= len(s) or not s[i].isdigit():
            break
        n = 0
        while i < len(s) and s[i].isdigit():
            n = n * 10 + int(s[i])
            i += 1
        v[k] = n
        if i + 1 < len(s) and s[i] == "." and s[i + 1].isdigit():
            i += 1
        else:
            break
    return v, s[i:]


def app_desc(data):
    """(version, project) from the first bytes of an app image, or ValueError."""
    if len(data) < DESC_OFF + 256:
        raise ValueError("the file is too short to be an app image")
    if data[0] != IMG_MAGIC:
        raise ValueError("not an ESP32 image (magic 0x%02x)" % data[0])
    if struct.unpack_from("<I", data, DESC_OFF)[0] != DESC_MAGIC:
        raise ValueError("no app descriptor (use %s, not the merged file)" % ASSET_NAME)
    v = data[VERSION_OFF:VERSION_OFF + 32].split(b"\0")[0].decode("ascii", "replace")
    p = data[PROJECT_OFF:PROJECT_OFF + 32].split(b"\0")[0].decode("ascii", "replace")
    return v, p


def http_get(url, token="", headers=None, limit=None, timeout=25):
    """(status, body). Status 0 means the request did not complete."""
    h = {"User-Agent": UA, "Accept": "application/vnd.github+json"}
    h.update(headers or {})
    req = urllib.request.Request(url, headers=h)
    if token:
        req.add_header("Authorization", "Bearer " + token)
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return r.status, (r.read(limit) if limit else r.read())
    except urllib.error.HTTPError as e:
        return e.code, e.read()
    except OSError as e:
        return 0, ("%s: %s" % (type(e).__name__, e)).encode()


def _json(status, body):
    try:
        return json.loads(body)
    except (ValueError, UnicodeDecodeError):
        return None


def check_release(repo, running, base=API, token="", timeout=25):
    """(ok, detail). Checks the latest release before the node installs it."""
    owner, _, name = repo.partition("/")
    if not owner or not name:
        return False, "the repo must be owner/name, not %r" % repo

    st, body = http_get("%s/repos/%s/%s/releases/latest" % (base, owner, name), token, timeout=timeout)
    if st == 0:
        return False, "couldn't reach GitHub (%s)" % body.decode("ascii", "replace")[:120]
    if st == 404:
        st2, body2 = http_get("%s/repos/%s/%s/releases?per_page=30" % (base, owner, name),
                              token, timeout=timeout)
        if st2 != 200:
            return False, "GitHub answered HTTP %d for the release list (set GITHUB_TOKEN if this is a rate limit)" % st2
        rels = _json(st2, body2) or []
        if rels:
            r0 = rels[0]
            tag = r0.get("tag_name") or "?"
            if r0.get("draft"):
                return False, ("the newest release is a draft (tag %s); publish it, then run again"
                               % tag)
            if r0.get("prerelease"):
                return False, ("the newest release is a prerelease (tag %s); publish a normal "
                               "release" % tag)
        return False, "no release is published for %s (a draft does not count)" % repo
    if st != 200:
        return False, "GitHub answered HTTP %d for the release list (set GITHUB_TOKEN if this is a rate limit)" % st
    rel = _json(st, body)
    if not isinstance(rel, dict):
        return False, "GitHub sent no release JSON"
    if rel.get("draft"):
        return False, "the newest release is a draft (tag %s); publish it, then run again" % rel.get("tag_name", "?")
    if rel.get("prerelease"):
        return False, "the newest release is a prerelease (tag %s); publish a normal release" % rel.get("tag_name", "?")

    tag = rel.get("tag_name") or ""
    if not tag:
        return False, "the release has no tag"
    tagver = tag[1:] if tag[:1] in ("v", "V") else tag
    if ver_cmp(tag, running) <= 0:
        return False, "release tag %s is not above the running %s" % (tag, running)

    assets = rel.get("assets") or []
    names = [a.get("name") for a in assets]
    if ASSET_NAME not in names:
        return False, "the release has no asset named %s (assets: %s)" % (ASSET_NAME, names or "none")
    if len(assets) != 1:
        return False, ("the release has %d assets; it must have only %s (assets: %s)"
                       % (len(assets), ASSET_NAME, names))
    asset = assets[0]
    url = asset.get("browser_download_url")
    if not url:
        return False, "the %s asset has no download URL" % ASSET_NAME

    # No token on the asset: it redirects to a signed storage URL, and the node
    # downloads it without auth too. The API calls above keep the token.
    st3, head = http_get(url, "",
                         headers={"Accept": "application/octet-stream", "Range": "bytes=0-%d" % (HEAD_BYTES - 1)},
                         limit=HEAD_BYTES, timeout=timeout)
    if st3 == 0:
        return False, "couldn't download the asset (%s)" % head.decode("ascii", "replace")[:120]
    if st3 not in (200, 206) or not head:
        return False, "could not read the asset header (HTTP %d)" % st3
    try:
        v, p = app_desc(head)
    except ValueError as e:
        return False, "the asset is not a usable app image: %s" % e
    if p != PROJECT_NAME:
        return False, "the asset is for project %r, not %s" % (p, PROJECT_NAME)
    if v != tagver:
        return False, "the asset says version %s, but the tag is %s" % (v, tag)
    if ver_cmp(v, running) <= 0:
        return False, "the asset says version %s, which is not above the running %s" % (v, running)
    return True, ("release %s is normal, has one asset %s with version %s (running %s)"
                  % (tag, ASSET_NAME, v, running))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--repo", help="owner/name, e.g. jeepnjonny/esp32-allstar")
    ap.add_argument("--running", help="the node's running version, e.g. 0.2.0")
    ap.add_argument("--file", help="read an app image from disk instead of GitHub")
    ap.add_argument("--expect", help="with --file: the version the image must carry")
    ap.add_argument("--api", default=os.environ.get("OTA_GITHUB_API", API))
    ap.add_argument("--token", default=os.environ.get("GITHUB_TOKEN", ""))
    a = ap.parse_args()

    if a.file:
        try:
            with open(a.file, "rb") as f:
                v, p = app_desc(f.read(HEAD_BYTES))
        except (OSError, ValueError) as e:
            sys.exit("FAIL: %s" % e)
        print("%s says version %s, project %s" % (a.file, v, p))
        if a.expect and v != a.expect:
            sys.exit("FAIL: expected version %s, got %s" % (a.expect, v))
        return 0
    if not a.repo or not a.running:
        ap.error("--repo and --running are needed, or use --file with --expect")
    ok, detail = check_release(a.repo, a.running, base=a.api, token=a.token)
    print(("PASS: " if ok else "FAIL: ") + detail)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
