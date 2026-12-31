/**************************************************************************/
/*  dedicated_server_docker.cpp                                           */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#include "dedicated_server_docker.h"

#include "core/config/engine.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "core/string/translation_server.h"

const char *DedicatedServerDocker::DEFAULT_PORTS = "7777/udp";
// Small images that have glibc (the program is built against it). Bump the tags here when the distributions move on.
const char *DedicatedServerDocker::BASE_NATIVE = "busybox:stable-glibc";
const char *DedicatedServerDocker::BASE_NEWER_GLIBC = "ubuntu:rolling";
const char *DedicatedServerDocker::BASE_CSHARP = "mcr.microsoft.com/dotnet/runtime-deps:10.0-noble";

Vector<DedicatedServerDocker::Port> DedicatedServerDocker::parse_ports(const String &p_text, String &r_error) {
	Vector<Port> ports;
	r_error = String();
	String text = p_text.replace(",", " ").replace(";", " ");
	for (const String &token : text.split(" ", false)) {
		const String t = token.strip_edges().to_lower();
		if (t.is_empty()) {
			continue;
		}
		String number_text = t;
		String protocol = "udp";
		const int slash = t.find_char('/');
		if (slash >= 0) {
			number_text = t.substr(0, slash);
			protocol = t.substr(slash + 1);
		}
		if (!number_text.is_valid_int() || protocol.is_empty() || (protocol != "udp" && protocol != "tcp")) {
			r_error = vformat(TTR("'%s' is not a port. Write for example 7777/udp or 8080/tcp."), token);
			return Vector<Port>();
		}
		const int number = number_text.to_int();
		if (number < 1 || number > 65535) {
			r_error = vformat(TTR("Port %d is out of range (1 to 65535)."), number);
			return Vector<Port>();
		}
		bool duplicate = false;
		for (const Port &existing : ports) {
			if (existing.number == number && existing.protocol == protocol) {
				duplicate = true;
			}
		}
		if (!duplicate) {
			Port port;
			port.number = number;
			port.protocol = protocol;
			ports.push_back(port);
		}
	}
	if (ports.is_empty()) {
		r_error = TTR("No port is set. Write for example 7777/udp.");
	} else if (ports.size() > 16) {
		r_error = TTR("More than 16 ports are not supported here.");
		return Vector<Port>();
	}
	return ports;
}

String DedicatedServerDocker::sanitize_image(const String &p_text, const String &p_fallback) {
	String text = p_text.strip_edges();
	String tag;
	const int colon = text.rfind_char(':');
	if (colon >= 0 && colon > text.rfind_char('/')) {
		tag = text.substr(colon + 1);
		text = text.substr(0, colon);
	}
	auto clean = [](const String &p_in, bool p_lower, bool p_slash) {
		String out;
		bool last_dash = false;
		for (int i = 0; i < p_in.length(); i++) {
			char32_t c = p_in[i];
			if (p_lower && c >= 'A' && c <= 'Z') {
				c = c - 'A' + 'a';
			}
			const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-' || (p_slash && c == '/');
			if (!ok) {
				if (!last_dash && !out.is_empty()) {
					out += "-";
				}
				last_dash = true;
				continue;
			}
			out += String::chr(c);
			last_dash = (c == '-');
		}
		while (!out.is_empty() && !((out[out.length() - 1] >= 'a' && out[out.length() - 1] <= 'z') || (out[out.length() - 1] >= '0' && out[out.length() - 1] <= '9') || (out[out.length() - 1] >= 'A' && out[out.length() - 1] <= 'Z'))) {
			out = out.substr(0, out.length() - 1);
		}
		return out;
	};
	// A registry with a port in front ("localhost:5000/arena") keeps its colon.
	String host;
	const int first_slash = text.find_char('/');
	if (first_slash > 0) {
		const String first = text.substr(0, first_slash);
		if (first.contains(":") || first.contains(".") || first == "localhost") {
			host = first.to_lower() + "/";
			text = text.substr(first_slash + 1);
		}
	}
	String name = clean(text, true, true);
	if (!host.is_empty() && !name.is_empty()) {
		name = host + name;
	}
	if (name.is_empty()) {
		name = clean(p_fallback, true, true);
	}
	if (name.is_empty()) {
		name = "game-server";
	}
	tag = clean(tag, false, false);
	if (tag.length() > 128) {
		tag = tag.substr(0, 128);
	}
	return tag.is_empty() ? name : name + ":" + tag;
}

DedicatedServerDocker::ElfInfo DedicatedServerDocker::scan_elf(const Vector<uint8_t> &p_bytes) {
	ElfInfo info;
	const int64_t size = p_bytes.size();
	const uint8_t *b = p_bytes.ptr();
	if (size < 64 || b[0] != 0x7f || b[1] != 'E' || b[2] != 'L' || b[3] != 'F') {
		return info;
	}
	if (b[4] != 2 || b[5] != 1) { // Only 64-bit little-endian programs (x86_64 and arm64).
		return info;
	}
	const int machine = b[18] | (b[19] << 8);
	if (machine == 62) {
		info.arch = "x86_64";
	} else if (machine == 183) {
		info.arch = "arm64";
	} else {
		return info;
	}
	info.valid = true;
	// The versions a program needs are plain text ("GLIBC_2.38") in its dynamic string table.
	static const char marker[] = "GLIBC_2.";
	const int marker_length = 8;
	for (int64_t i = 0; i + marker_length + 1 < size; i++) {
		if (b[i] != 'G' || b[i + 1] != 'L') {
			continue;
		}
		if (memcmp(b + i, marker, marker_length) != 0) {
			continue;
		}
		int minor = 0;
		int digits = 0;
		int64_t j = i + marker_length;
		while (j < size && b[j] >= '0' && b[j] <= '9' && digits < 4) {
			minor = minor * 10 + (b[j] - '0');
			j++;
			digits++;
		}
		if (digits > 0 && minor > info.glibc_minor) {
			info.glibc_major = 2;
			info.glibc_minor = minor;
		}
		i = j - 1;
	}
	return info;
}

DedicatedServerDocker::ElfInfo DedicatedServerDocker::scan_elf_file(const String &p_path) {
	if (!FileAccess::exists(p_path)) {
		return ElfInfo();
	}
	return scan_elf(FileAccess::get_file_as_bytes(p_path));
}

String DedicatedServerDocker::platform_for_arch(const String &p_arch) {
	if (p_arch == "x86_64") {
		return "linux/amd64";
	}
	if (p_arch == "arm64") {
		return "linux/arm64";
	}
	return String();
}

String DedicatedServerDocker::get_default_base(bool p_csharp) {
	return p_csharp ? String(BASE_CSHARP) : String(BASE_NATIVE);
}

String DedicatedServerDocker::choose_base(const ElfInfo &p_elf, bool p_csharp) {
	if (!p_csharp && p_elf.valid && p_elf.glibc_major != 0 && (p_elf.glibc_major > BASE_NATIVE_GLIBC_MAJOR || (p_elf.glibc_major == BASE_NATIVE_GLIBC_MAJOR && p_elf.glibc_minor > BASE_NATIVE_GLIBC_MINOR))) {
		return BASE_NEWER_GLIBC;
	}
	return get_default_base(p_csharp);
}

String DedicatedServerDocker::get_dockerfile_base(const String &p_dockerfile) {
	for (const String &line : p_dockerfile.split("\n")) {
		const String trimmed = line.strip_edges();
		if (trimmed.to_upper().begins_with("FROM ")) {
			const Vector<String> parts = trimmed.substr(5).strip_edges().split(" ", false);
			for (const String &part : parts) {
				if (!part.begins_with("--")) {
					return part;
				}
			}
		}
	}
	return String();
}

String DedicatedServerDocker::check_glibc(const ElfInfo &p_elf, const Settings &p_settings) {
	if (!p_elf.valid || p_elf.glibc_major == 0) {
		return String();
	}
	if (p_settings.base_image != get_default_base(p_settings.csharp)) {
		return String(); // A base image of the developer: its glibc is not known here (the smoke test after the build finds out).
	}
	const int base_major = p_settings.csharp ? BASE_CSHARP_GLIBC_MAJOR : BASE_NATIVE_GLIBC_MAJOR;
	const int base_minor = p_settings.csharp ? BASE_CSHARP_GLIBC_MINOR : BASE_NATIVE_GLIBC_MINOR;
	if (p_elf.glibc_major < base_major || (p_elf.glibc_major == base_major && p_elf.glibc_minor <= base_minor)) {
		return String();
	}
	return vformat(TTR("The server program needs glibc %d.%d, but the base image %s has %d.%d, so the program will not start in the image. Use an export template that was built on an older Linux (the templates of a release are), or, if you compile the engine yourself, build the server template in an older system: python3 tools/godot-noa/build_slim_template.py --server --container. Or set \"Server Docker Base\" to a newer distribution (for example ubuntu:rolling) that has glibc %d.%d or newer."), p_elf.glibc_major, p_elf.glibc_minor, p_settings.base_image, base_major, base_minor, p_elf.glibc_major, p_elf.glibc_minor);
}

static String _port_list(const Vector<DedicatedServerDocker::Port> &p_ports, const String &p_separator, bool p_publish) {
	String out;
	for (int i = 0; i < p_ports.size(); i++) {
		if (i > 0) {
			out += p_separator;
		}
		if (p_publish) {
			out += vformat("%d:%d/%s", p_ports[i].number, p_ports[i].number, p_ports[i].protocol);
		} else {
			out += vformat("%d/%s", p_ports[i].number, p_ports[i].protocol);
		}
	}
	return out;
}

String DedicatedServerDocker::make_dockerfile(const Settings &p_settings) {
	const int port = p_settings.ports.is_empty() ? 7777 : p_settings.ports[0].number;
	String publish;
	for (const Port &p : p_settings.ports) {
		publish += vformat(" -p %d:%d/%s", p.number, p.number, p.protocol);
	}
	String t;
	t += "# Docker image for the dedicated server of " + p_settings.project + ". Written by the export, never overwritten: change it as you like.\n";
	t += "#\n";
	t += "# Build:  docker build -t " + p_settings.image + " .\n";
	t += "# Run:    docker run -d --name " + p_settings.name + " --stop-timeout 45 --read-only --tmpfs /tmp -v " + p_settings.name + "-data:/data" + publish + " " + p_settings.image + "\n";
	t += "# Or:     docker compose up -d     (docker-compose.yml next to this file)\n";
	t += "#\n";
	t += "# - The image holds the program and the game package only (see .dockerignore). Settings are SERVER_* environment variables\n";
	t += "#   (SERVER_PORT, SERVER_MAX_PLAYERS, ...) or a server.cfg that you mount to /app/server.cfg (see docker-compose.yml). No password is baked into the image.\n";
	t += "# - /data is the only place that is written: saves, and the health file. Logs go to stdout (docker logs).\n";
	t += "# - The program runs as user " + itos(USER_ID) + ", not as root. For a bind mount instead of a volume: chown the folder to " + itos(USER_ID) + ".\n";
	t += "# - Add -i to the run line to type server commands later with 'docker attach' (leave with Ctrl+P, Ctrl+Q).\n";
	t += "# - A stop (SIGTERM) lets the game save; ServerRuntime waits up to 30 s, so keep --stop-timeout above that.\n";
	t += "FROM " + p_settings.base_image + "\n\n";
	t += "ENV HOME=/data \\\n    XDG_DATA_HOME=/data \\\n    SERVER_PORT=" + itos(port) + " \\\n    SERVER_HEALTH_FILE=/data/.server-health";
	if (p_settings.csharp) {
		t += " \\\n    DOTNET_EnableDiagnostics=0";
	}
	t += "\n\n";
	// WORKDIR creates the folder with the owner of the USER line before it, so /data is writable without a RUN step
	// (a RUN step could not run when an arm64 image is built on an x86_64 computer).
	t += "USER " + itos(USER_ID) + ":" + itos(USER_ID) + "\n";
	t += "WORKDIR /data\n";
	t += "WORKDIR /app\n";
	t += "COPY --chown=" + itos(USER_ID) + ":" + itos(USER_ID) + " . /app/\n";
	t += "VOLUME [\"/data\"]\n";
	t += "EXPOSE " + _port_list(p_settings.ports, " ", false) + "\n";
	t += "STOPSIGNAL SIGTERM\n";
	t += "# Unhealthy when the main loop of the game stopped (ServerRuntime writes the time to the health file every 5 seconds).\n";
	t += "HEALTHCHECK --interval=15s --timeout=3s --start-period=40s --retries=3 \\\n  CMD [\"/bin/sh\", \"-c\", \"[ $(( $(date +%s) - $(stat -c %Y /data/.server-health) )) -lt 25 ]\"]\n";
	t += "ENTRYPOINT [\"/app/" + p_settings.exe + "\", \"--\", \"--server\"]\n";
	return t;
}

String DedicatedServerDocker::make_dockerignore(const Settings &p_settings) {
	String t;
	t += "# Written by the export, never overwritten. Keeps everything out of the image that is not part of the game.\n";
	t += "# server.cfg and .env can hold passwords: they are mounted or passed when the container starts, never copied into the image.\n";
	t += "Dockerfile\n.dockerignore\ndocker-compose*.yml\nserver.cfg\n.env\n.env.*\n*.server-report.txt\nstart-server.sh\nstart-server.bat\n*.service\n*.log\n*.md\n.git\n";
	return t;
}

String DedicatedServerDocker::make_compose(const Settings &p_settings) {
	const int port = p_settings.ports.is_empty() ? 7777 : p_settings.ports[0].number;
	String t;
	t += "# docker compose up -d --build   starts the server " + p_settings.project + ". Written by the export, never overwritten.\n";
	t += "# Stop: docker compose down (the game gets time to save). Logs: docker compose logs -f. Terminal commands: docker attach " + p_settings.name + "\n";
	t += "services:\n";
	t += "  " + p_settings.name + ":\n";
	t += "    image: " + p_settings.image + "\n";
	t += "    build: .\n";
	t += "    restart: unless-stopped\n";
	t += "    stdin_open: true\n";
	t += "    stop_grace_period: 45s\n";
	t += "    ports:\n";
	for (const Port &p : p_settings.ports) {
		t += vformat("      - \"%d:%d/%s\"\n", p.number, p.number, p.protocol);
	}
	t += "    environment:\n";
	t += "      SERVER_PORT: \"" + itos(port) + "\"\n";
	t += "      # SERVER_MAX_PLAYERS: \"16\"\n";
	t += "      # Secrets: write SERVER_PASSWORD=... into a file named .env next to this file (it is not part of the image), then:\n";
	t += "      # SERVER_PASSWORD: \"${SERVER_PASSWORD}\"\n";
	t += "    volumes:\n";
	t += "      - data:/data\n";
	t += "      # Settings from a file instead of SERVER_* variables: remove the # in front of the next line. It is off by default because\n";
	t += "      # Docker Desktop refuses to mount a folder that is not shared with it (Settings > Resources > File sharing).\n";
	t += "      # - ./server.cfg:/app/server.cfg:ro\n";
	t += "    read_only: true\n";
	t += "    tmpfs:\n";
	t += "      - /tmp\n";
	t += "    cap_drop:\n";
	t += "      - ALL\n";
	t += "    security_opt:\n";
	t += "      - no-new-privileges:true\n";
	t += "    logging:\n";
	t += "      driver: json-file\n";
	t += "      options:\n";
	t += "        max-size: \"10m\"\n";
	t += "        max-file: \"3\"\n\n";
	t += "volumes:\n";
	t += "  data:\n";
	return t;
}

String DedicatedServerDocker::find_tool(String &r_problem) {
	r_problem = String();
	String installed_but_down;
	for (const char *tool : { "docker", "podman" }) {
		String out;
		int code = -1;
		List<String> args;
		args.push_back("--version");
		if (OS::get_singleton()->execute(tool, args, &out, &code, true) != OK || code != 0) {
			continue;
		}
		List<String> info;
		info.push_back("info");
		String info_out;
		int info_code = -1;
		if (OS::get_singleton()->execute(tool, info, &info_out, &info_code, true) == OK && info_code == 0) {
			return tool;
		}
		installed_but_down = tool;
	}
	if (!installed_but_down.is_empty()) {
		r_problem = vformat(TTR("%s is installed, but it does not answer. Start Docker Desktop (or the docker service) and export again."), installed_but_down);
	} else {
		r_problem = TTR("Neither docker nor podman was found. The Dockerfile is written; build the image on a computer that has one of them.");
	}
	return String();
}

static String _tail(const String &p_text, int p_lines) {
	Vector<String> lines = p_text.strip_edges().split("\n");
	String out;
	for (int i = MAX(0, lines.size() - p_lines); i < lines.size(); i++) {
		out += lines[i].strip_edges() + "\n";
	}
	return out.strip_edges();
}

String DedicatedServerDocker::build_image(const String &p_tool, const String &p_dir, const Settings &p_settings, const ElfInfo &p_elf, String &r_log) {
	List<String> args;
	args.push_back("build");
	if (p_tool == "podman") {
		// Podman writes OCI images by default, and those drop the HEALTHCHECK line.
		args.push_back("--format");
		args.push_back("docker");
	}
	args.push_back("-t");
	args.push_back(p_settings.image);
	const String platform = platform_for_arch(p_elf.arch);
	if (!platform.is_empty()) {
		args.push_back("--platform");
		args.push_back(platform);
	}
	args.push_back(p_dir);
	int code = -1;
	Error err = OS::get_singleton()->execute(p_tool, args, &r_log, &code, true);
	if (err != OK || code != 0) {
		return vformat(TTR("%s build failed (exit code %d). Last lines:\n%s"), p_tool, code, _tail(r_log, 12));
	}
	// Smoke test: start the program once with --version. A program that needs a newer glibc than the base image, or a missing
	// library, fails right here with a clear message. Only possible when the image has the processor type of this computer.
	if (!p_elf.arch.is_empty() && p_elf.arch == Engine::get_singleton()->get_architecture_name()) {
		List<String> run;
		run.push_back("run");
		run.push_back("--rm");
		run.push_back("--entrypoint");
		run.push_back("/app/" + p_settings.exe);
		run.push_back(p_settings.image);
		run.push_back("--version");
		String out;
		int run_code = -1;
		err = OS::get_singleton()->execute(p_tool, run, &out, &run_code, true);
		if (err != OK || run_code != 0) {
			return vformat(TTR("The image was built, but the program does not start inside it:\n%s"), _tail(out, 6));
		}
		r_log += "\nSmoke test: " + out.strip_edges();
	}
	return String();
}
