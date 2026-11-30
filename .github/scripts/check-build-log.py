# Lists the warnings in build logs as GitHub annotations, and fails if there are any and --fail is given
# usage: check-build-log.py [--fail] LOG...
import os
import re
import sys

# GCC, Clang, ld, slangc and emcc: "file:line:col: warning: message"; MSVC and MSBuild: "file(line,col): warning C4100: message"
COMPILER = re.compile(r"^(?:(?P<file>.+?)(?::(?P<line>\d+)(?::\d+)?|\((?P<mline>\d+)(?:,\d+)?\))?:\s*)?warning(?:\s+[A-Z]+\d+)?\s*:\s*(?P<message>.*)$", re.IGNORECASE)
CMAKE = re.compile(r"^CMake (?:Deprecation )?Warning")

def relative(path):
	path = path.strip().replace("\\", "/")
	workspace = os.environ.get("GITHUB_WORKSPACE", os.getcwd()).replace("\\", "/").rstrip("/") + "/"
	if path.lower().startswith(workspace.lower()):
		return path[len(workspace):]
	return path

def escape(text):
	return text.replace("%", "%25").replace("\r", "%0D").replace("\n", "%0A")

def main():
	fail = "--fail" in sys.argv
	logs = [arg for arg in sys.argv[1:] if arg != "--fail"]
	seen = set()
	for log in logs:
		# A step that failed before it wrote its log
		if not os.path.exists(log):
			continue
		with open(log, encoding="utf-8", errors="replace") as file:
			for line in file:
				# MSBuild appends the project to each line and repeats every warning in its summary
				line = re.sub(r"\s+\[[^\]]+\.vcxproj\]$", "", line.strip())
				if line in seen:
					continue
				match = COMPILER.match(line.strip())
				if match:
					seen.add(line)
					number = match["line"] or match["mline"]
					if number:
						print(f"::warning file={relative(match['file'])},line={number}::{escape(match['message'])}")
					else:
						print(f"::warning::{escape(line.strip())}")
				elif CMAKE.match(line):
					seen.add(line)
					print(f"::warning::{escape(line)}")
	print(f"{len(seen)} warning(s) in the build log")
	return 1 if fail and seen else 0

if __name__ == "__main__":
	sys.exit(main())
