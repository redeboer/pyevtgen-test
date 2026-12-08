# /// script
# requires-python = ">=3.12"
# dependencies = ["packaging"]
# ///
# cspell:ignore buildinfo doctrees nojekyll
"""Build the GitHub Pages site with versioned documentation and a package index.

The GitHub releases are the only storage: each release holds the distributions of a
version and its documentation as a zip file, and the site is rebuilt from all
releases on every deployment. The documentation of each version is served under
``<version>/`` and its distributions are listed in the PEP 503 index under
``simple/``. The index links to the native wheels and the source distribution on the
release, because they would exceed the size limit of GitHub Pages. Pyodide wheels are
copied to the site, because ``micropip`` in a browser needs the cross-origin headers
that only GitHub Pages provides. The browser apps, JupyterLite, the marimo
explorer and the marimo notebooks, are only published for the newest version.
"""

from __future__ import annotations

import argparse
import hashlib
import html
import json
import shutil
import tomllib
import zipfile
from pathlib import Path

from packaging.utils import parse_sdist_filename, parse_wheel_filename
from packaging.version import Version

PACKAGE = "pyevtgen"
APPS = ("lite", "explorer", "notebooks")
"""Directories of the browser apps, which are only published for the newest version."""
NOT_VERSIONED = (*APPS, "simple", ".doctrees", ".buildinfo")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    local = commands.add_parser("local-index", help="Index of local distributions only")
    local.add_argument("dist", type=Path)
    local.add_argument("site", type=Path)
    build = commands.add_parser("build", help="Build the site from all releases")
    build.add_argument(
        "releases",
        type=Path,
        help="Directory per release tag with the assets.json of 'gh release view', "
        "the Pyodide wheels and the documentation zip file",
    )
    build.add_argument("site", type=Path, help="Output directory")
    build.add_argument("--site-url", required=True, help="URL of the published site")
    args = parser.parse_args()
    if args.command == "local-index":
        write_local_index(args.dist, args.site)
    else:
        build_site(args.releases, args.site, args.site_url.rstrip("/"))


def write_local_index(dist: Path, site: Path) -> None:
    index_dir = site / "simple" / PACKAGE
    index_dir.mkdir(parents=True, exist_ok=True)
    files = {}
    for path in distributions(dist):
        shutil.copy(path, index_dir)
        files[path.name] = {"url": path.name, "sha256": sha256(path)}
    write_index(site, files)


def build_site(releases: Path, site: Path, site_url: str) -> None:
    index_dir = site / "simple" / PACKAGE
    index_dir.mkdir(parents=True)
    files: dict[str, dict[str, str]] = {}
    docs: dict[Version, Path] = {}
    for release in sorted(p for p in releases.iterdir() if p.is_dir()):
        version = Version(release.name)
        assets = json.loads((release / "assets.json").read_text())["assets"]
        for asset in assets:
            name = asset["name"]
            if name == f"{PACKAGE}-{release.name}-docs.zip":
                docs[version] = release / name
            if not is_distribution(name):
                continue
            url = asset["url"]
            if "pyemscripten" in name:
                shutil.copy(release / name, index_dir)
                url = name
            files[name] = {
                "url": url,
                "sha256": asset["digest"].removeprefix("sha256:"),
            }
    write_index(site, files)

    versions = sorted(docs, reverse=True)
    for version in versions:
        target = site / str(version)
        extract(docs[version], target, exclude=NOT_VERSIONED)
        write_app_redirects(target, marimo_notebooks(docs[version]))
    newest = versions[0]
    extract(docs[newest], site, include=APPS)
    write_versions(site, versions, site_url)
    (site / "index.html").write_text(redirect_page(f"{newest}/"))
    (site / ".nojekyll").touch()


def extract(
    archive: Path,
    target: Path,
    *,
    include: tuple[str, ...] | None = None,
    exclude: tuple[str, ...] = (),
) -> None:
    """Extract the top-level entries of a zip file that are included and not excluded."""
    with zipfile.ZipFile(archive) as zip_file:
        for member in zip_file.namelist():
            top = member.split("/", maxsplit=1)[0]
            if top in exclude or (include is not None and top not in include):
                continue
            zip_file.extract(member, target)


def marimo_notebooks(archive: Path) -> list[str]:
    """Names of the marimo notebooks in the documentation of a version."""
    with zipfile.ZipFile(archive) as zip_file:
        return sorted({
            member.split("/")[1]
            for member in zip_file.namelist()
            if member.startswith("notebooks/") and member.count("/") > 1
        })


def write_app_redirects(target: Path, notebooks: list[str]) -> None:
    """Forward the app links of a version's documentation to the apps at the root."""
    pages = [("lite/lab/index.html", "../../../"), ("explorer/index.html", "../../")]
    pages += [(f"notebooks/{name}/index.html", "../../../") for name in notebooks]
    for page, root in pages:
        path = target / page
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(redirect_page(f"{root}{page}", keep_query=True))


def redirect_page(url: str, *, keep_query: bool = False) -> str:
    query = " + window.location.search" if keep_query else ""
    return (
        "<!DOCTYPE html>\n"
        f'<meta http-equiv="refresh" content="0; url={html.escape(url)}">\n'
        f"<script>window.location.replace({json.dumps(url)}{query});</script>\n"
    )


def write_versions(site: Path, versions: list[Version], site_url: str) -> None:
    entries = []
    for i, version in enumerate(versions):
        entry = {"version": str(version), "url": f"{site_url}/{version}/"}
        if i == 0:
            entry["name"] = f"{version} (latest)"
            entry["preferred"] = True
        entries.append(entry)
    (site / "versions.json").write_text(json.dumps(entries, indent=2) + "\n")


def write_index(site: Path, files: dict[str, dict[str, str]]) -> None:
    pyproject = tomllib.loads(Path("pyproject.toml").read_text())
    requires_python = html.escape(pyproject["project"]["requires-python"])
    lines = ["<!DOCTYPE html>"]
    for name in sorted(files, key=lambda n: (get_version(n), n)):
        entry = files[name]
        href = f"{entry['url']}#sha256={entry['sha256']}"
        lines.append(
            f'<a href="{html.escape(href)}" data-requires-python="{requires_python}">'
            f"{html.escape(name)}</a><br>"
        )
    index_dir = site / "simple" / PACKAGE
    (index_dir / "index.html").write_text("\n".join(lines) + "\n")
    (site / "simple" / "index.html").write_text(
        f'<!DOCTYPE html>\n<a href="{PACKAGE}/">{PACKAGE}</a>\n'
    )


def distributions(directory: Path) -> list[Path]:
    return sorted(p for p in directory.iterdir() if is_distribution(p.name))


def is_distribution(filename: str) -> bool:
    return filename.endswith((".whl", ".tar.gz"))


def get_version(filename: str) -> Version:
    if filename.endswith(".whl"):
        return parse_wheel_filename(filename)[1]
    return parse_sdist_filename(filename)[1]


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


if __name__ == "__main__":
    main()
