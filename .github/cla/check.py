"""Check public signatures using only trusted base-branch code and GitHub metadata."""
import json
import os
import re
from pathlib import Path
from urllib.request import Request, urlopen

REPO = "paell0/pontella"
OWNER = 211838750
CONTEXT = "Pontella CLA v2.0"
# The unlinked authors of these five commits are attributed via the original
# submission, PR #28. Attribution never constitutes acceptance.
HYPRLAND = (301097654, "ikermiranda98")
ATTRIBUTIONS = dict.fromkeys((
    "89f9d48f92cad0614fe5e100cb9c3e79964f89e1",
    "03e6119c6a2432343a88f40aa7afff1c6f5da25c",
    "98eb2af380c02f0e408906ad5f5bace03f695efa",
    "fe3a1a7bce695a4ee5d0d10954757bb6f4e9732c",
    "1370f759983dc4bc7dcdbb93fff15432a78221ae",
), HYPRLAND)


def api(path, body=None):
    url = "https://api.github.com/" + (path if path == "graphql" else f"repos/{REPO}/{path}")
    headers = {"Authorization": "Bearer " + os.environ["GH_TOKEN"],
               "Content-Type": "application/json", "User-Agent": "Pontella-CLA"}
    with urlopen(Request(url, json.dumps(body).encode() if body else None, headers), timeout=30) as r:
        return json.load(r)


def pages(path):
    page = 1
    while True:
        batch = api(f"{path}?per_page=100&page={page}")
        yield from batch
        if len(batch) < 100:
            break
        page += 1


def authors(number, sha):
    # Include co-authors. Never use self-declared commit names as signatures.
    query = """query($number:Int!, $cursor:String){
      repository(owner:"paell0",name:"pontella"){pullRequest(number:$number){
        headRefOid commits(first:50, after:$cursor){
          pageInfo{hasNextPage endCursor}
          nodes{commit{oid authors(first:50){totalCount nodes{user{databaseId login}}}}}
        }
      }}
    }"""
    cursor = None
    while True:
        result = api("graphql", {"query": query, "variables": {"number": number, "cursor": cursor}})
        if result.get("errors"):
            raise RuntimeError("Cannot read commit authors")
        pr = result["data"]["repository"]["pullRequest"]
        if pr["headRefOid"] != sha:
            raise RuntimeError("Revision changed during verification")
        for node in pr["commits"]["nodes"]:
            commit = node["commit"]
            people = commit["authors"]
            if len(people["nodes"]) != people["totalCount"] or not people["nodes"]:
                raise RuntimeError("Incomplete authorship data")
            for index, person in enumerate(people["nodes"]):
                user = person["user"]
                # Cursor Agent is a tool credit on #30, not a second human.
                # Never exempt the primary author or the PR submitter.
                if index > 0 and user and user["databaseId"] == 199161495 and user["login"] == "cursoragent":
                    continue
                if user and user["databaseId"]:
                    yield user["databaseId"], user["login"]
                elif index == 0 and commit["oid"] in ATTRIBUTIONS:
                    yield ATTRIBUTIONS[commit["oid"]]
                else:
                    raise RuntimeError("Unlinked author on " + commit["oid"] +
                                       ". Link the commit to GitHub or review attribution on main.")
        info = pr["commits"]["pageInfo"]
        if not info["hasNextPage"]:
            return
        cursor = info["endCursor"]


STATEMENT = f"I agree to the {CONTEXT} for my current and future contributions to {REPO}."
PR_COMMENT = re.compile(rf"https://github[.]com/{re.escape(REPO)}/pull/[0-9]+#issuecomment-[0-9]+")


def verify(number, people, comments):
    required = dict(people)
    if number == 35:
        required[HYPRLAND[0]] = HYPRLAND[1]
    required.pop(OWNER, None)
    records = []
    if required:
        # GitHub's repository-wide issue comments include closed and merged PRs.
        # Only accept a standalone statement from the contributor's own account.
        for comment in comments:
            user = comment["user"]
            if (user and user["type"] == "User" and user["id"] in required
                    and PR_COMMENT.fullmatch(comment["html_url"])
                    and comment["body"].strip() == STATEMENT):
                required.pop(user["id"])
                records.append((user["id"], comment["html_url"], comment["updated_at"]))
                if not required:
                    break
    return required, records


def check(number):
    pr = api(f"pulls/{number}")
    if pr["base"]["ref"] != "main" or (pr["state"] != "open" and number != 24):
        return
    sha = pr["head"]["sha"]
    if not re.fullmatch("[0-9a-f]{40}", sha):
        raise ValueError("Invalid revision")
    url = f"https://github.com/{REPO}/actions/runs/{os.environ['GITHUB_RUN_ID']}"

    def status(state, detail):
        if pr["state"] == "open":
            api(f"statuses/{sha}", {"state": state, "context": CONTEXT,
                                    "description": detail[:140], "target_url": url})

    status("pending", "Checking contributor permissions")
    try:
        people = [(pr["user"]["id"], pr["user"]["login"]), *authors(number, sha)]
        history = "issues/comments" if pr["state"] == "open" else f"issues/{number}/comments"
        missing, records = verify(number, people, pages(history))
        if api(f"pulls/{number}")["head"]["sha"] != sha:
            raise RuntimeError("Revision changed")
    except Exception:
        status("error", "Could not verify all authors. See workflow log.")
        raise
    with Path(os.environ["GITHUB_STEP_SUMMARY"]).open("a", encoding="utf8") as out:
        print(f"## PR #{number} · {CONTEXT}", file=out)
        print(f"[Read the agreement](https://github.com/{REPO}/blob/{os.environ['CLA_REF']}/CLA.md)", file=out)
        for uid, link, date in records:
            print(f"\nSigned by GitHub ID {uid} on {date}: {link}", file=out)
        if missing:
            names = ", ".join(sorted(missing.values()))
            print(f"\nWaiting for: {names}. Each missing author should post this once on PR #{number}:\n", file=out)
            print(f"\n```text\n{STATEMENT}\n```", file=out)
    if missing:
        status("failure", "Signature required: " + names)
        raise SystemExit("Missing CLA signatures. See job summary.")
    status("success", "All required signatures verified")


if __name__ == "__main__":
    check(int(os.environ["PR_NUMBER"]))
