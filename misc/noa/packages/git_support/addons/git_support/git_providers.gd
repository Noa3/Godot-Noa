@tool
extends RefCounted
## Git itself speaks to every host (GitHub, GitLab, GitGud, Codeberg, Gitea, Bitbucket, your own
## server). What differs are the web pages: where a repository, a commit or a new pull request
## lives. This file knows those addresses and nothing else.

const KINDS := {
	"github": "GitHub",
	"gitlab": "GitLab",
	"bitbucket": "Bitbucket",
	"gitea": "Gitea / Forgejo",
	"sourcehut": "SourceHut",
	"azure": "Azure DevOps",
	"generic": "Git server",
}

## Hosts that are known to run a given software. More hosts can be added in the editor setting
## git_support/self_hosted_hosts (host name -> github, gitlab, gitea, bitbucket).
const KNOWN_HOSTS := {
	"github.com": "github",
	"gitlab.com": "gitlab",
	"gitgud.io": "gitlab",
	"bitbucket.org": "bitbucket",
	"codeberg.org": "gitea",
	"gitea.com": "gitea",
	"git.sr.ht": "sourcehut",
	"dev.azure.com": "azure",
	"ssh.dev.azure.com": "azure",
}

## Pages where a new empty repository is made (the user pastes the clone address afterwards).
const CREATE_PAGES := {
	"GitHub": "https://github.com/new",
	"GitLab": "https://gitlab.com/projects/new",
	"GitGud": "https://gitgud.io/projects/new",
	"Codeberg": "https://codeberg.org/repo/create",
	"Bitbucket": "https://bitbucket.org/repo/create",
	"SourceHut": "https://git.sr.ht/create",
}


## Reads the usual address forms:
##   https://host/owner/repo.git     git@host:owner/repo.git     ssh://git@host:22/owner/repo.git
## Result: host, path (owner/repo), web_url (https://host/owner/repo) and kind, or {} if not understood.
static func parse_remote(url: String, extra_hosts: Dictionary = {}) -> Dictionary:
	var text := url.strip_edges()
	var host := ""
	var path := ""
	var scheme_end := text.find("://")
	if scheme_end != -1:
		var rest := text.substr(scheme_end + 3)
		var slash := rest.find("/")
		if slash == -1:
			return {}
		var authority := rest.substr(0, slash)
		path = rest.substr(slash + 1)
		host = authority.get_slice("@", authority.get_slice_count("@") - 1)
		if host.contains(":"):
			host = host.get_slice(":", 0)
	elif text.contains("@") and text.contains(":"):
		var after_at := text.substr(text.find("@") + 1)
		host = after_at.get_slice(":", 0)
		path = after_at.substr(after_at.find(":") + 1)
	else:
		return {}
	path = path.trim_prefix("/").trim_suffix("/").trim_suffix(".git")
	if host.is_empty() or path.is_empty():
		return {}
	host = host.to_lower()
	if host.begins_with("ssh.dev.azure.com"):
		host = "dev.azure.com"
	return {"host": host, "path": path, "web_url": "https://%s/%s" % [host, path], "kind": kind_of(host, extra_hosts)}


static func kind_of(host: String, extra_hosts: Dictionary = {}) -> String:
	if extra_hosts.has(host):
		return str(extra_hosts[host])
	if KNOWN_HOSTS.has(host):
		return KNOWN_HOSTS[host]
	if host.begins_with("gitlab."):
		return "gitlab"
	if host.begins_with("gitea.") or host.begins_with("forgejo."):
		return "gitea"
	if host.begins_with("bitbucket."):
		return "bitbucket"
	if host.ends_with(".visualstudio.com"):
		return "azure"
	return "generic"


static func kind_name(kind: String) -> String:
	return KINDS.get(kind, "Git server")


static func commit_url(remote: Dictionary, sha: String) -> String:
	match remote.get("kind", "generic"):
		"gitlab":
			return "%s/-/commit/%s" % [remote["web_url"], sha]
		"bitbucket":
			return "%s/commits/%s" % [remote["web_url"], sha]
		"sourcehut":
			return "%s/commit/%s" % [remote["web_url"], sha]
		"azure":
			return "%s/commit/%s" % [remote["web_url"], sha]
		_:
			return "%s/commit/%s" % [remote["web_url"], sha]


static func branch_url(remote: Dictionary, branch: String) -> String:
	match remote.get("kind", "generic"):
		"gitlab":
			return "%s/-/tree/%s" % [remote["web_url"], branch.uri_encode()]
		"bitbucket":
			return "%s/src/%s" % [remote["web_url"], branch.uri_encode()]
		"sourcehut":
			return "%s/tree/%s" % [remote["web_url"], branch.uri_encode()]
		"azure":
			return "%s?version=GB%s" % [remote["web_url"], branch.uri_encode()]
		_:
			return "%s/tree/%s" % [remote["web_url"], branch.uri_encode()]


## Page for a new pull request (merge request) of a branch, or "" if the host has none.
static func new_pull_request_url(remote: Dictionary, branch: String) -> String:
	var encoded := branch.uri_encode()
	match remote.get("kind", "generic"):
		"github":
			return "%s/compare/%s?expand=1" % [remote["web_url"], encoded]
		"gitlab":
			return "%s/-/merge_requests/new?merge_request%%5Bsource_branch%%5D=%s" % [remote["web_url"], encoded]
		"bitbucket":
			return "%s/pull-requests/new?source=%s" % [remote["web_url"], encoded]
		"gitea":
			return "%s/pulls" % remote["web_url"]
		"azure":
			return "%s/pullrequestcreate?sourceRef=%s" % [remote["web_url"], encoded]
	return ""
