@tool
extends RefCounted
## Looks at the files of a commit for things that must not end up in a repository: private keys,
## tokens, passwords, export credentials. It only warns; the developer decides.

const NAME_RULES := [
	[".pem", "a certificate or key file"],
	[".key", "a key file"],
	[".p12", "a certificate with a private key"],
	[".pfx", "a certificate with a private key"],
	[".p8", "an Apple signing key"],
	[".jks", "an Android signing key store"],
	[".keystore", "an Android signing key store"],
	[".gpg", "an encrypted key or file"],
]

const EXACT_NAMES := {
	"id_rsa": "an SSH private key",
	"id_dsa": "an SSH private key",
	"id_ecdsa": "an SSH private key",
	"id_ed25519": "an SSH private key",
	".git-credentials": "stored git passwords",
	".netrc": "stored passwords",
	"export_credentials.cfg": "the export credentials of the editor",
	"credentials.json": "credentials",
	"secrets.json": "secrets",
	"secrets.cfg": "secrets",
	"google-services.json": "Firebase settings with an API key",
	"serviceaccount.json": "a cloud service account key",
	"service-account.json": "a cloud service account key",
}

const SKIP_EXTENSIONS := ["png", "jpg", "jpeg", "webp", "svg", "gif", "bmp", "tga", "exr", "hdr", "dds", "ktx", "ktx2", "basis",
	"wav", "ogg", "mp3", "flac", "mp4", "webm", "ogv", "glb", "gltf", "fbx", "obj", "blend", "ttf", "otf", "woff", "woff2",
	"zip", "pck", "dll", "so", "dylib", "exe", "a", "lib", "bin", "scn", "res", "ctex", "mesh", "tscn_bak"]

const CONTENT_RULES := [
	["-----BEGIN [A-Z ]*PRIVATE KEY-----", "a private key"],
	["AKIA[0-9A-Z]{16}", "an AWS access key"],
	["gh[pousr]_[A-Za-z0-9]{36,}", "a GitHub token"],
	["github_pat_[A-Za-z0-9_]{50,}", "a GitHub token"],
	["glpat-[A-Za-z0-9_\\-]{20,}", "a GitLab token"],
	["xox[baprs]-[A-Za-z0-9\\-]{10,}", "a Slack token"],
	["AIza[0-9A-Za-z_\\-]{35}", "a Google API key"],
	["sk-ant-[A-Za-z0-9_\\-]{20,}", "an Anthropic API key"],
	["sk-[A-Za-z0-9]{40,}", "an API key"],
	["(?i)(password|passwd|secret|api[_-]?key|access[_-]?token|auth[_-]?token)[\"']?\\s*[:=]\\s*[\"'][^\"'\\s$%{]{12,}[\"']", "a password or token in the text"],
]

const MAX_SCAN_BYTES := 262144

var _compiled: Array = []


func _init() -> void:
	for rule in CONTENT_RULES:
		var regex := RegEx.new()
		if regex.compile(rule[0]) == OK:
			_compiled.append([regex, rule[1]])


## paths: absolute file paths. Returns [{path, reason}], at most one reason per file.
func scan(paths: PackedStringArray) -> Array:
	var findings: Array = []
	for path in paths:
		var reason := scan_file(path)
		if not reason.is_empty():
			findings.append({"path": path, "reason": reason})
	return findings


func scan_file(path: String) -> String:
	var file_name := path.get_file().to_lower()
	if EXACT_NAMES.has(file_name):
		return EXACT_NAMES[file_name]
	if file_name == ".env" or (file_name.begins_with(".env.") and not file_name.ends_with(".example") and not file_name.ends_with(".sample")):
		return "an environment file with settings and secrets"
	for rule in NAME_RULES:
		if file_name.ends_with(rule[0]):
			return rule[1]
	if file_name.contains("signing") and (file_name.contains("key") or file_name.contains("cert")):
		return "a signing key"
	if SKIP_EXTENSIONS.has(path.get_extension().to_lower()):
		return ""
	var file := FileAccess.open(path, FileAccess.READ)
	if file == null:
		return ""
	var length := file.get_length()
	if length == 0 or length > 4 * MAX_SCAN_BYTES:
		return ""
	var sample := file.get_buffer(mini(length, MAX_SCAN_BYTES))
	if sample.has(0):
		return ""
	var text := sample.get_string_from_utf8()
	for rule in _compiled:
		if (rule[0] as RegEx).search(text) != null:
			return rule[1]
	return ""
