#!/usr/bin/env python3
# Security batch846: About saveSummary name walk must treat a
# planted DANGLING symlink at "Vision OS System Report[ N].txt"
# in Documents as taken. NewOnly rightly refuses to write
# through the link, but the old taken-check QFileInfo::exists()
# follows links, saw the dangling name as free, and failed the
# whole save with "Could not write ... File exists" instead of
# advancing to the next name (same shape as recorder batch838).
# The behavioural regression lives in save-test.cpp (planted
# links at 3/4, save must land at 5, target never created);
# this static contract pins the taken-check itself.
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
rel = "apps/glass-about/src/backend.cpp"
src = (root / rel).read_text()
fails = []
if "QFileInfo(path).isSymLink()" not in src:
    fails.append(f"{rel} saveSummary taken-check lacks isSymLink")
if "batch846" not in src:
    fails.append("batch846 contract comment missing in About backend.cpp")
test = (root / "apps/glass-about/tests/save-test.cpp").read_text()
if "batch846" not in test or "isSymLink" not in test:
    fails.append("save-test.cpp dangling-link regression missing")
for f in fails:
    print("FAIL", f)
print("ALL PASS" if not fails else f"{len(fails)} FAIL")
sys.exit(1 if fails else 0)
