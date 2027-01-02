"""Only reuse a successful Tests run for the same PR merge tree and base."""
import json
import os
import re
from urllib.request import Request, urlopen


def api(path):
    url = f"https://api.github.com/repos/{os.environ['GITHUB_REPOSITORY']}/{path}"
    request = Request(url, headers={"Authorization": "Bearer " + os.environ["GH_TOKEN"]})
    with urlopen(request, timeout=8) as response:
        return json.load(response)


def verified(sha, base, tree):
    if not all(re.fullmatch("[0-9a-f]{40}", value or "") for value in (sha, base, tree)):
        return False
    for pr in api(f"commits/{sha}/pulls"):
        if (pr["merge_commit_sha"] != sha or not pr["merged_at"] or pr["base"]["ref"] != "main"):
            continue
        head = pr["head"]["sha"]
        runs = api(f"actions/workflows/tests.yml/runs?event=pull_request&status=success&head_sha={head}")
        for run in runs["workflow_runs"][:5]:
            if run["head_sha"] != head or run["conclusion"] != "success" or run["event"] != "pull_request":
                continue
            jobs = api(f"actions/runs/{int(run['id'])}/jobs")
            marker = f"PR {pr['number']} base {base} tree {tree}"
            for job in jobs["jobs"]:
                if job["name"] != "Ubuntu 24.04" or job["conclusion"] != "success":
                    continue
                if any(step["name"] == marker and step["conclusion"] == "success" for step in job["steps"]):
                    print("Reusing successful Tests run", run["id"])
                    return True
    return False


def already_tested(sha, base, tree):
    try:
        return verified(sha, base, tree)
    except (OSError, KeyError, TypeError, ValueError) as error:
        print("No confirmed PR result. Running tests.", type(error).__name__)
        return False
