"""Copies CygnusX2's pages about music into guide/music, for EL13 to bring along.

    python scripts/copy_guide.py ../cygnusX2

The pages are changed in CygnusX2 only, never here: this replaces all of guide/music. What is about Rack is in guide/rack, and is
written here.
"""
import re
import shutil
import subprocess
import sys
from pathlib import Path

SECTIONS = ("theory", "writing", "sound-design", "mixing", "mastering", "genres", "performance")
# These are about working in CygnusX2 itself. guide/rack/listening.md stands for the first.
LEFT_OUT = {"mixing/listening-with-numbers.md", "mixing/recording.md"}

source = Path(sys.argv[1]).resolve() / "docs"
target = Path(__file__).resolve().parent.parent / "guide" / "music"
pages = [p for s in SECTIONS for p in sorted((source / s).glob("*.md")) if p.name != "README.md" and p.relative_to(source).as_posix() not in LEFT_OUT]
if len(pages) < 20:
    sys.exit(f"only {len(pages)} pages in {source}: is that CygnusX2?")
names = {p.relative_to(source).as_posix() for p in pages}
shutil.rmtree(target, ignore_errors=True)


def link(match, page):
    words, to = match.group(1), match.group(2)
    if re.match(r"[a-z]+:|#", to):
        return match.group(0)
    path = (page.parent / to.split("#")[0]).resolve()
    if path.is_relative_to(source) and path.relative_to(source).as_posix() in names:
        return match.group(0)
    if path.name == "listening-with-numbers.md":
        return f"[{words}](../../rack/listening.md)"
    return words  # a page that is not brought along


for page in pages:
    text = re.sub(r"\[([^\]]+)\]\(([^)\s]+)\)", lambda m: link(m, page), page.read_text(encoding="utf-8"))
    to = target / page.relative_to(source)
    to.parent.mkdir(parents=True, exist_ok=True)
    to.write_text(text, encoding="utf-8", newline="\n")
commit = subprocess.run(["git", "-C", str(source), "rev-parse", "--short", "HEAD"], capture_output=True, text=True).stdout.strip()
(target / "FROM.txt").write_text(f"Copied from CygnusX2 at {commit} by scripts/copy_guide.py. Change the pages there.\n", newline="\n")
print(f"{len(pages)} pages, {sum(p.stat().st_size for p in target.rglob('*.md')) // 1024} KB, from {commit}")
