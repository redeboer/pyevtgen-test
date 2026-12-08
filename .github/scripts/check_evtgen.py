# cspell:ignore HEPMC PYTHIAVER
# /// script
# requires-python = ">=3.12"
# ///
"""Check for a new EvtGen release and update the pin in CMakeLists.txt to it.

Writes the outputs ``update``, ``tag`` and ``version`` to ``$GITHUB_OUTPUT`` and a
Markdown report with the remaining manual steps to the file given as argument. The
report compares the dependency versions that EvtGen recommends in its
``setupEvtGen.sh`` with the pinned ones, and lists the headers that changed in the
release, marking those that the bindings include.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import sys
import urllib.parse
import urllib.request
from pathlib import Path

PROJECT = "evtgen/evtgen"
API = f"https://gitlab.cern.ch/api/v4/projects/{urllib.parse.quote(PROJECT, safe='')}"
REPOSITORY = f"https://gitlab.cern.ch/{PROJECT}"
CMAKE_LISTS = Path("CMakeLists.txt")
TAG_PATTERN = re.compile(r"^R(\d+)-(\d+)-(\d+)$")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("report", type=Path, help="Output file for the Markdown report")
    args = parser.parse_args()
    cmake = CMAKE_LISTS.read_text()
    current = pinned(cmake, "PYEVTGEN_EVTGEN_TAG")
    latest = max(release_tags(), key=tag_key)
    if tag_key(latest) <= tag_key(current):
        args.report.write_text(f"EvtGen {to_version(current)} is the latest release.\n")
        write_outputs(update="false")
        return
    url = f"{REPOSITORY}/-/archive/{latest}/evtgen-{latest}.tar.gz"
    cmake = update_pin(cmake, current, latest, sha256(url))
    CMAKE_LISTS.write_text(cmake)
    args.report.write_text(report(cmake, current, latest))
    write_outputs(update="true", tag=latest, version=to_version(latest))


def release_tags() -> list[str]:
    tags = get_json(f"{API}/repository/tags?per_page=100")
    return [tag["name"] for tag in tags if TAG_PATTERN.match(tag["name"])]


def tag_key(tag: str) -> tuple[int, ...]:
    match = TAG_PATTERN.match(tag)
    if match is None:
        msg = f"Not an EvtGen release tag: {tag}"
        raise ValueError(msg)
    return tuple(int(number) for number in match.groups())


def to_version(tag: str) -> str:
    return ".".join(str(number) for number in tag_key(tag))


def pinned(cmake: str, name: str) -> str:
    match = re.search(rf"set\({name} (\S+)\)", cmake)
    if match is None:
        msg = f"{name} is not set in {CMAKE_LISTS}"
        raise ValueError(msg)
    return match.group(1)


def update_pin(cmake: str, current: str, latest: str, checksum: str) -> str:
    cmake = cmake.replace(
        f"set(PYEVTGEN_EVTGEN_TAG {current})", f"set(PYEVTGEN_EVTGEN_TAG {latest})"
    )
    return re.sub(
        r"(/evtgen-\$\{PYEVTGEN_EVTGEN_TAG\}\.tar\.gz\n\s*URL_HASH SHA256=)[0-9a-f]{64}",
        rf"\g<1>{checksum}",
        cmake,
    )


def report(cmake: str, current: str, latest: str) -> str:
    version = to_version(latest)
    setup = get_text(f"{REPOSITORY}/-/raw/{latest}/setupEvtGen.sh")
    intro = (
        f"EvtGen [{version}]({REPOSITORY}/-/tags/{latest}) has been released. This "
        f"pull request updates the pinned version from {to_version(current)} and "
        f"the checksum of the source archive. See the [release notes]"
        f"({REPOSITORY}/-/blob/{latest}/History.md) for the changes."
    )
    lines = [
        intro,
        "",
        "## Remaining steps",
        "",
    ]
    for name, recommended_var, pinned_var in [
        ("Pythia8", "PYTHIAVER", "PYEVTGEN_PYTHIA8_VERSION"),
        ("HepMC3", "HEPMC3VER", "PYEVTGEN_HEPMC3_VERSION"),
    ]:
        recommended = re.search(
            rf'^{recommended_var}="?([^"\s]+)"?', setup, re.MULTILINE
        )
        current_pin = pinned(cmake, pinned_var)
        if recommended is None:
            lines.append(f"- [ ] Check which {name} version EvtGen {version} needs.")
        elif recommended.group(1) != current_pin:
            relation = "a newer" if recommended.group(1) > current_pin else "an older"
            lines.append(
                f"- [ ] EvtGen {version} recommends {name} {recommended.group(1)}, "
                f"{relation} version than the pinned {current_pin}. Update "
                f"`{pinned_var}` and its checksum in `CMakeLists.txt` if needed."
            )
    changed = changed_headers(current, latest)
    included = included_headers()
    bound = sorted(set(changed) & included)
    if bound:
        lines.append(
            "- [ ] Adapt the bindings to the headers that they include and that "
            "changed: " + ", ".join(f"`{header}`" for header in bound) + "."
        )
    other = sorted(set(changed) - included)
    if other:
        lines.append(
            "- [ ] Check whether the other changed headers add classes or methods "
            "that the bindings should expose: "
            + ", ".join(f"`{header}`" for header in other)
            + "."
        )
    lines.extend([
        "- [ ] Update the documentation and tests for changed behavior.",
        f"- [ ] After merging, tag the commit as `{version}.0` to publish it.",
        "",
    ])
    return "\n".join(lines)


def changed_headers(current: str, latest: str) -> list[str]:
    query = urllib.parse.urlencode({"from": current, "to": latest})
    comparison = get_json(f"{API}/repository/compare?{query}")
    return sorted(
        diff["new_path"]
        for diff in comparison["diffs"]
        if diff["new_path"].endswith(".hh")
    )


def included_headers() -> set[str]:
    headers = set()
    for path in Path("src").glob("*.[ch]*"):
        headers.update(re.findall(r'#include "(Evt\w+/\w+\.hh)"', path.read_text()))
    return headers


def sha256(url: str) -> str:
    digest = hashlib.sha256()
    with urllib.request.urlopen(url, timeout=300) as response:  # ruff: ignore[suspicious-url-open-usage]
        while chunk := response.read(1 << 20):
            digest.update(chunk)
    return digest.hexdigest()


def get_text(url: str) -> str:
    with urllib.request.urlopen(url, timeout=60) as response:  # ruff: ignore[suspicious-url-open-usage]
        return response.read().decode()


def get_json(url: str):  # ruff: ignore[missing-return-type-undocumented-public-function]
    return json.loads(get_text(url))


def write_outputs(**outputs: str) -> None:
    path = os.environ.get("GITHUB_OUTPUT")
    lines = "".join(f"{key}={value}\n" for key, value in outputs.items())
    if path:
        with Path(path).open("a") as stream:
            stream.write(lines)
    else:
        sys.stdout.write(lines)


if __name__ == "__main__":
    main()
