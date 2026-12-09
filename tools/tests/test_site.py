import json
import re
from html.parser import HTMLParser
from pathlib import Path

import pytest
from PIL import Image

from og import secrets, site

SHA = "a" * 40
INDEX_HEAD = "# Capture index\n\n| date | camera | image path | full 40-char SHA |\n|---|---|---|---|\n"
BUILDS_HEAD = ("| version | build_id | git_sha | uploaded_utc | development_live_utc | "
               "development_replaced_utc | default_live_utc | default_replaced_utc | notes |\n"
               "|---|---|---|---|---|---|---|---|---|\n")


def entry(sid, goal, cams, clip="null"):
    caps = "\n".join(f"![{c}](media/{sid}/{c}.webp)" for c in cams)
    return (f"---\nid: {sid}\ndate: {sid[:10]}\ngoal: \"{goal}\"\nstart_sha: {SHA}\n"
            f"end_sha: {SHA}\ndecisions: [ADR-0007]\ncameras: [{', '.join(cams)}]\n"
            f"clip: {clip}\n---\n\n# {sid}: {goal}\n\n## Narrative\n\nDid *things*.\n\n"
            f"## Captures\n\n{caps}\n")


def webp(path: Path):
    path.parent.mkdir(parents=True, exist_ok=True)
    Image.new("RGB", (8, 8), "gray").save(path, "WEBP")


@pytest.fixture
def repo(tmp_path):
    r = tmp_path / "repo"
    d = r / "docs"
    (d / "devlog").mkdir(parents=True)
    ids = [("2026-11-20-a", "first goal", ["cam-one"]),
           ("2026-11-22-b", "third <goal>", ["cam-one", "cam-two"]),
           ("2026-11-21-c", "second goal", ["cam-one"])]
    rows = ""
    for sid, goal, cams in ids:
        (d / "devlog" / f"{sid}-x.md").write_text(entry(sid, goal, cams, "https://example.com/c.mp4"
                                                        if sid.endswith("b") else "null"), "utf-8")
        for c in cams:
            webp(d / "devlog" / "media" / sid / f"{c}.webp")
            rows += f"| {sid[:10]} | {c} | docs/devlog/media/{sid}/{c}.webp | {SHA} |\n"
    (d / "devlog" / "TEMPLATE.md").write_text("---\nid: {{id}}\n---\n", "utf-8")
    (d / "captures").mkdir()
    (d / "captures" / "INDEX.md").write_text(INDEX_HEAD + rows, "utf-8")
    (d / "steam").mkdir()
    (d / "steam" / "BUILDS.md").write_text(
        "# Steam build ledger\n\n" + BUILDS_HEAD +
        "| 0.1.0 | 12345 | " + SHA + " | 2026-11-22T10:00:00Z | 2026-11-22T10:05:00Z | | | | first |\n",
        "utf-8")
    (d / "decisions").mkdir()
    (d / "decisions" / "0001-use-files.md").write_text(
        "# 0001: Use files\n\nStatus: Accepted\nDate: 2026-11-01\n\n## Context\n\nBecause.\n", "utf-8")
    (d / "OPEN-DECISIONS.md").write_text(
        "# Open decisions\n\n## Open\n\n| ID | Question | Why it matters | Blocks | Options known |"
        " GitHub Issue | Status |\n|---|---|---|---|---|---|---|\n"
        "| OD-001 | Core loop? | Matters | proto | a; b | [#1](https://github.com/x/y/issues/1)"
        " | Open |\n\n## Resolved\n\n| ID | Question | Decision record | GitHub Issue |\n"
        "|---|---|---|---|\n| OD-000 | Old? | [0001](decisions/0001-use-files.md) | - |\n", "utf-8")
    (d / "milestones").mkdir()
    (d / "milestones" / "m1-start.md").write_text(
        "# Milestone 1: start\n\n![](../../docs/devlog/media/2026-11-20-a/cam-one.webp)\n", "utf-8")
    return r


class Links(HTMLParser):
    def __init__(self):
        super().__init__()
        self.links = []

    def handle_starttag(self, tag, attrs):
        for k, v in attrs:
            if k in ("href", "src") and v:
                self.links.append(v)


def links_of(page: Path):
    p = Links()
    p.feed(page.read_text("utf-8"))
    return p.links


def test_builds_all_pages_from_fixture_repo(repo, tmp_path):
    out = tmp_path / "_site"
    site.build(repo, out)
    for rel in ["index.html", "devlog.html", "gallery.html", "decisions.html", "builds.html", "404.html",
                "devlog/2026-11-20-a.html", "devlog/2026-11-21-c.html",
                "devlog/2026-11-22-b.html", "static/site.css"]:
        assert (out / rel).is_file(), rel
    index = (out / "index.html").read_text("utf-8")
    assert index.index("2026-11-22-b") < index.index("2026-11-21-c") < index.index("2026-11-20-a")
    assert "third &lt;goal&gt;" in index and "<goal>" not in index
    devlog = (out / "devlog.html").read_text("utf-8")
    assert devlog.index("2026-11-22-b") < devlog.index("2026-11-21-c") < devlog.index("2026-11-20-a")
    assert "Did <em>things</em>" in (out / "devlog/2026-11-22-b.html").read_text("utf-8")
    assert "OD-001" in (out / "decisions.html").read_text("utf-8")
    assert "Use files" in (out / "decisions.html").read_text("utf-8")
    assert "12345" in (out / "builds.html").read_text("utf-8")


def test_empty_repo_builds_with_empty_state(tmp_path):
    r = tmp_path / "empty"
    (r / "docs" / "devlog").mkdir(parents=True)
    out = tmp_path / "_site"
    site.build(r, out)
    assert "No sessions yet" in (out / "index.html").read_text("utf-8")
    assert "No captures yet" in (out / "gallery.html").read_text("utf-8")
    assert "No builds yet" in (out / "builds.html").read_text("utf-8")
    assert (out / "decisions.html").is_file()


def test_gallery_orders_by_date_per_camera(repo, tmp_path):
    out = tmp_path / "_site"
    site.build(repo, out)
    html = (out / "gallery.html").read_text("utf-8")
    cams = {}
    for m in re.finditer(r'data-camera="([^"]+)" data-shots=\'([^\']*)\'', html):
        cams[m.group(1)] = json.loads(m.group(2).replace("&quot;", '"'))
    assert set(cams) == {"cam-one", "cam-two"}
    assert [s["date"] for s in cams["cam-one"]] == ["2026-11-20", "2026-11-21", "2026-11-22"]
    assert [s["date"] for s in cams["cam-two"]] == ["2026-11-22"]
    assert cams["cam-one"][0]["src"] == "media/2026-11-20-a/cam-one.webp"


def test_gallery_hides_a_retired_cameras_later_shots(repo, tmp_path):
    # Issue #98: a camera retired on a date keeps its earlier shots and says what replaced it.
    (repo / "docs" / "captures" / "cameras.json").write_text(json.dumps([
        {"name": "cam-one", "retired": "2026-11-21", "replacedBy": "cam-two"},
        {"name": "cam-two"}]), "utf-8")
    out = tmp_path / "_site"
    site.build(repo, out)
    html = (out / "gallery.html").read_text("utf-8")
    cams = {m.group(1): json.loads(m.group(2).replace("&quot;", '"'))
            for m in re.finditer(r'data-camera="([^"]+)" data-shots=\'([^\']*)\'', html)}
    assert [s["date"] for s in cams["cam-one"]] == ["2026-11-20"]
    assert [s["date"] for s in cams["cam-two"]] == ["2026-11-22"]
    assert "Retired 2026-11-21; see cam-two." in html


def test_no_absolute_or_broken_internal_links(repo, tmp_path):
    out = tmp_path / "_site"
    site.build(repo, out)
    pages = list(out.rglob("*.html"))
    assert len(pages) >= 8
    for page in pages:
        for link in links_of(page):
            if re.match(r"(https?:|mailto:|#)", link):
                continue
            assert not link.startswith("/"), (page, link)
            target = (page.parent / link.split("#")[0]).resolve()
            assert target.exists(), (page.relative_to(out), link)


def test_site_contains_no_secret_findings(repo, tmp_path):
    out = tmp_path / "_site"
    site.build(repo, out)
    assert secrets.scan_paths([p for p in out.rglob("*") if p.is_file()]) == []


def test_no_external_scripts_or_fonts(repo, tmp_path):
    out = tmp_path / "_site"
    site.build(repo, out)
    for page in out.rglob("*.html"):
        text = page.read_text("utf-8")
        assert not re.search(r"<(script|link)[^>]+(src|href)=\"https?:", text)


def test_unsafe_entry_id_is_skipped(repo, tmp_path):
    text = entry("2026-11-23-e", "evil", []).replace("id: 2026-11-23-e", "id: ../../escape")
    (repo / "docs/devlog/evil.md").write_text(text, "utf-8")
    out = tmp_path / "site"
    site.build(repo, out)
    assert not (tmp_path / "escape.html").exists()
    assert not any("escape" in p.name for p in out.rglob("*.html"))


def test_non_http_clip_is_not_linked(repo, tmp_path):
    (repo / "docs/devlog/2026-11-23-d-x.md").write_text(
        entry("2026-11-23-d", "js clip", [], "javascript:alert(1)"), "utf-8")
    out = tmp_path / "site"
    site.build(repo, out)
    html = (out / "index.html").read_text("utf-8") + (out / "devlog/2026-11-23-d.html").read_text("utf-8")
    assert "javascript:" not in html


def test_decision_links_to_other_docs_are_rewritten(repo, tmp_path):
    d = repo / "docs"
    (d / "decisions" / "0002-links.md").write_text(
        "# 0002: Links\n\nStatus: Accepted\nDate: 2026-11-02\n\n## Links\n\n"
        "- [0001](0001-use-files.md)\n- [checklist](../steam/SETUP-CHECKLIST.md#top)\n", "utf-8")
    out = tmp_path / "_site"
    site.build(repo, out)
    page = (out / "decisions" / "0002-links.html").read_text("utf-8")
    assert 'href="../decisions/0001-use-files.html"' in page
    assert ".md" not in "".join(links_of(out / "decisions" / "0002-links.html"))
    assert site.broken_links(out) == []


def test_link_to_a_repository_file_that_is_not_a_page_goes_to_github(repo, tmp_path):
    # A decision may link the script it is about. The file exists in the repository, so the link
    # is valid there; the site does not publish it, and the build must not call the link broken.
    (repo / ".git").mkdir()
    (repo / ".git" / "config").write_text(
        '[remote "origin"]\n\turl = https://github.com/someone/project.git\n', "utf-8")
    (repo / "tools").mkdir()
    (repo / "tools" / "run.ps1").write_text("exit 0\n", "utf-8")
    (repo / "docs" / "decisions" / "0002-script.md").write_text(
        "# 0002: Script\n\nStatus: Accepted\nDate: 2026-11-02\n\n"
        "See [the script](../../tools/run.ps1#L1).\n", "utf-8")
    out = tmp_path / "_site"
    site.build(repo, out)
    page = (out / "decisions" / "0002-script.html").read_text("utf-8")
    assert 'href="https://github.com/someone/project/blob/main/tools/run.ps1#L1"' in page


def test_build_fails_on_a_broken_relative_link(repo, tmp_path):
    (repo / "docs" / "decisions" / "0003-bad.md").write_text(
        "# 0003: Bad\n\nStatus: Accepted\nDate: 2026-11-03\n\n[gone](missing-page.html)\n", "utf-8")
    with pytest.raises(SystemExit, match="missing-page.html"):
        site.build(repo, tmp_path / "_site")


def test_real_repo_site_has_no_broken_links(tmp_path):
    real = Path(__file__).resolve().parents[2]
    site.build(real, tmp_path / "_site")
    assert site.broken_links(tmp_path / "_site") == []


def test_builds_page_links_commit_changes_and_release_notes(repo, tmp_path):
    (repo / ".git").mkdir()
    (repo / ".git" / "config").write_text(
        '[remote "origin"]\n\turl = https://github.com/someone/project.git\n', "utf-8")
    ledger = repo / "docs" / "steam" / "BUILDS.md"
    second = "b" * 40
    ledger.write_text(ledger.read_text("utf-8") + "| 0.1.1 | 12346 | " + second +
                      " | 2026-11-23T10:00:00Z | 2026-11-23T10:05:00Z | | | | second |\n", "utf-8")
    out = tmp_path / "_site"
    site.build(repo, out)
    page = (out / "builds.html").read_text("utf-8")
    assert f"https://github.com/someone/project/commit/{second}" in page
    assert f"https://github.com/someone/project/compare/{SHA}...{second}" in page
    assert "changes since 0.1.0" in page
    assert "https://github.com/someone/project/releases/tag/v0.1.1" in page
    assert page.index("0.1.1") < page.index("12345")  # newest build first
    # Readable columns, not the ledger's names; short times; the build still live says so.
    assert "development_live_utc" not in page and "Development branch" in page
    assert "2026-11-23 10:05" in page and "2026-11-23T10:05:00Z" not in page
    assert "live now" in page
    assert 'data-label="What changed">second' in page


def test_builds_page_escapes_a_ledger_cell_that_is_not_a_commit(repo, tmp_path):
    (repo / ".git").mkdir()
    (repo / ".git" / "config").write_text(
        '[remote "origin"]\n\turl = https://github.com/someone/project.git\n', "utf-8")
    ledger = repo / "docs" / "steam" / "BUILDS.md"
    odd = '"><script>alert(1)</script>'
    ledger.write_text(ledger.read_text("utf-8") + "| 0.1.1 | 12346 | " + odd +
                      " | 2026-11-23T10:00:00Z | 2026-11-23T10:05:00Z | | | | second |\n"
                      "| 0.1.2 | 12347 | " + "c" * 40 +
                      " | 2026-11-24T10:00:00Z | 2026-11-24T10:05:00Z | | | | third |\n", "utf-8")
    out = tmp_path / "_site"
    site.build(repo, out)
    page = (out / "builds.html").read_text("utf-8")
    assert "<script>" not in page
    # A compare link needs a commit on both sides; the good rows still get theirs.
    assert "compare/" not in page
    assert f"https://github.com/someone/project/commit/{'c' * 40}" in page


def test_steam_status_names_the_build_live_on_each_branch():
    ledger = (BUILDS_HEAD
              + "| 0.1.0 | 1 | " + SHA + " | t | 2026-11-22T10:05:00Z | 2026-11-23T10:05:00Z | 2026-11-22T11:00:00Z | | a |\n"
              + "| 0.1.1 | 2 | " + SHA + " | t | 2026-11-23T10:05:00Z | | | | b |\n")
    text = site.steam_status(ledger)
    assert '<a href="builds.html">0.1.1</a> on the private development branch' in text
    assert '<a href="builds.html">0.1.0</a> on the default branch' in text
    assert text.startswith("Build ")
    only_dev = site.steam_status(BUILDS_HEAD + "| 0.1.0 | 1 | " + SHA + " | t | 2026-11-22T10:05:00Z | | | | a |\n")
    assert "default" not in only_dev


def test_pages_name_their_canonical_address(repo, tmp_path):
    (repo / ".git").mkdir()
    (repo / ".git" / "config").write_text(
        '[remote "origin"]\n\turl = https://github.com/Someone/project.git\n', "utf-8")
    out = tmp_path / "_site"
    site.build(repo, out)
    base = "https://someone.github.io/project/"
    assert f'<link rel="canonical" href="{base}">' in (out / "index.html").read_text("utf-8")
    assert f'<link rel="canonical" href="{base}builds.html">' in (out / "builds.html").read_text("utf-8")
    assert 'rel="canonical"' not in (out / "404.html").read_text("utf-8")


def test_social_tags_match_the_canonical_address_and_name_the_image(repo, tmp_path):
    (repo / ".git").mkdir()
    (repo / ".git" / "config").write_text(
        '[remote "origin"]\n\turl = https://github.com/Someone/project.git\n', "utf-8")
    out = tmp_path / "_site"
    site.build(repo, out)
    base = "https://someone.github.io/project/"
    index = (out / "index.html").read_text("utf-8")
    assert f'<meta property="og:url" content="{base}">' in index
    assert "<title>Combat Simulator: a physics combat sandbox, built in public</title>" in index
    assert f'<meta property="og:image" content="{base}{site.SOCIAL_IMAGE}">' in index
    assert '<meta property="og:image:width" content="1200">' in index
    assert 'name="twitter:image:alt"' in index
    assert "<title>Steam builds - Combat Simulator</title>" in (out / "builds.html").read_text("utf-8")
    assert '<meta property="og:type" content="article">' in (out / "devlog/2026-11-22-b.html").read_text("utf-8")


def test_not_found_page_is_not_indexed_and_links_from_the_site_root(repo, tmp_path):
    (repo / ".git").mkdir()
    (repo / ".git" / "config").write_text(
        '[remote "origin"]\n\turl = https://github.com/Someone/project.git\n', "utf-8")
    out = tmp_path / "_site"
    site.build(repo, out)
    page = (out / "404.html").read_text("utf-8")
    assert '<meta name="robots" content="noindex">' in page
    # Served at any depth, so its links start from the root path, never from the page.
    assert 'href="/project/index.html"' in page and 'href="/project/static/site.css"' in page


def test_decisions_page_links_each_open_question_to_its_issue(repo, tmp_path):
    (repo / ".git").mkdir()
    (repo / ".git" / "config").write_text(
        '[remote "origin"]\n\turl = https://github.com/someone/project.git\n', "utf-8")
    out = tmp_path / "_site"
    site.build(repo, out)
    page = (out / "decisions.html").read_text("utf-8")
    assert '<a href="https://github.com/someone/project/issues/1">#1</a>' in page
    assert '<td class="id">OD-001</td>' in page


def test_feed_lists_entries_newest_first_with_absolute_links(repo, tmp_path):
    import xml.etree.ElementTree as ET
    (repo / ".git").mkdir()
    (repo / ".git" / "config").write_text(
        '[remote "origin"]\n\turl = https://github.com/Someone/project.git\n', "utf-8")
    out = tmp_path / "_site"
    site.build(repo, out)
    ns = {"a": "http://www.w3.org/2005/Atom"}
    feed = ET.parse(out / "feed.xml").getroot()
    links = [e.find("a:link", ns).get("href") for e in feed.findall("a:entry", ns)]
    assert links == [f"https://someone.github.io/project/devlog/2026-11-{d}.html"
                     for d in ("22-b", "21-c", "20-a")]
    assert feed.findall("a:entry", ns)[0].find("a:title", ns).text == "third <goal>"
    assert 'href="feed.xml"' in (out / "index.html").read_text("utf-8")


def test_feed_is_valid_and_empty_without_a_github_origin(repo, tmp_path):
    import xml.etree.ElementTree as ET
    out = tmp_path / "_site"
    site.build(repo, out)
    feed = ET.parse(out / "feed.xml").getroot()
    assert feed.findall("{http://www.w3.org/2005/Atom}entry") == []


def test_home_page_reads_status_and_the_build_from_the_repo(repo, tmp_path):
    readme = "# X\n\n## In the build\n\n- **Moves.** A punch and a kick.\n\n## Next\n\nnot this\n"
    (repo / "README.md").write_text(readme, "utf-8")
    out = tmp_path / "_site"
    site.build(repo, out)
    home = (out / "index.html").read_text("utf-8")
    assert "A punch and a kick." in home and "not this" not in home
    # The current section is marked in the navigation.
    assert 'data-nav="home" aria-current="page"' in home
    assert 'data-nav="devlog" aria-current="page"' in (out / "devlog.html").read_text("utf-8")
    assert (out / "robots.txt").is_file()
    assert (out / "404.html").is_file()


def test_home_page_links_a_decision_named_in_the_readme(repo, tmp_path):
    # The home page is at the site root, one level above the pages fix_links was written for.
    (repo / "README.md").write_text(
        "# Game\n\n## In the build\n\nFiles, by [decision 0001](docs/decisions/0001-use-files.md).\n",
        "utf-8")
    out = tmp_path / "_site"
    site.build(repo, out)
    assert 'href="decisions/0001-use-files.html"' in (out / "index.html").read_text("utf-8")


def test_readme_section_stops_at_the_next_heading():
    text = "# T\n\n## In the build\n\nA\n\n### Sub\n\nB\n\n## Other\n\nC\n"
    assert site.readme_section(text, "In the build") == "A\n\n### Sub\n\nB"
    assert site.readme_section(text, "Missing") == ""


def test_broken_links_resolves_root_path_links_from_the_site_root(tmp_path):
    (tmp_path / "static").mkdir()
    (tmp_path / "static" / "site.css").write_text("", "utf-8")
    (tmp_path / "404.html").write_text(
        '<a href="/project/static/site.css">ok</a><a href="/project/gone.html">gone</a>', "utf-8")
    assert site.broken_links(tmp_path, "/project/") == [("404.html", "/project/gone.html")]
    assert site.broken_links(tmp_path) == []
