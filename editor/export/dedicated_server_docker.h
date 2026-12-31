/**************************************************************************/
/*  dedicated_server_docker.h                                             */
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

#pragma once

#include "core/string/ustring.h"
#include "core/templates/vector.h"

// Godot-Noa: files and checks for running a dedicated server export in a container (Docker or Podman).
// Everything here is plain text and byte handling, so it can be tested without a container tool.
class DedicatedServerDocker {
public:
	struct Port {
		int number = 0;
		String protocol; // "udp" or "tcp"
	};

	struct ElfInfo {
		bool valid = false; // An ELF file of a kind that a Linux image can run.
		String arch; // "x86_64" or "arm64" (empty for others).
		int glibc_major = 0; // Highest GLIBC_x.y version the program needs (0 = none found).
		int glibc_minor = 0;
	};

	struct Settings {
		String project; // Project name, for comments.
		String exe; // File name of the program in the export folder.
		String name; // Lower case name for the image, service and container.
		String image; // Image name with optional tag.
		Vector<Port> ports;
		String base_image;
		bool csharp = false; // The export has a "data_*" folder with the .NET runtime.
	};

	static const int USER_ID = 10001;
	static const char *DEFAULT_PORTS;
	static const char *BASE_NATIVE;
	static const char *BASE_CSHARP;
	// Used instead of BASE_NATIVE when the program needs a newer glibc than BASE_NATIVE has (a template built on a rolling distribution).
	static const char *BASE_NEWER_GLIBC;
	// glibc of the default base images (Debian 13 / Ubuntu 24.04 are the oldest that may be used).
	static const int BASE_NATIVE_GLIBC_MAJOR = 2;
	static const int BASE_NATIVE_GLIBC_MINOR = 41;
	static const int BASE_CSHARP_GLIBC_MAJOR = 2;
	static const int BASE_CSHARP_GLIBC_MINOR = 39;

	// "7777/udp, 7778/tcp" -> ports. A number alone means UDP (ENet and most game servers). An empty list or an error
	// returns no ports and sets r_error.
	static Vector<Port> parse_ports(const String &p_text, String &r_error);
	// Lower case image name that Docker accepts ("My Game" -> "my-game"). Keeps ":tag" and a registry path.
	static String sanitize_image(const String &p_text, const String &p_fallback);

	static ElfInfo scan_elf(const Vector<uint8_t> &p_bytes);
	static ElfInfo scan_elf_file(const String &p_path);
	// "linux/amd64" for "x86_64", "linux/arm64" for "arm64", empty for others.
	static String platform_for_arch(const String &p_arch);

	static String get_default_base(bool p_csharp);
	// The base image to use when the developer did not choose one: the small default, or BASE_NEWER_GLIBC if the
	// program (C# excluded) needs a newer glibc than the small default has.
	static String choose_base(const ElfInfo &p_elf, bool p_csharp);
	// "FROM" image of the first stage of a Dockerfile text, empty if there is none.
	static String get_dockerfile_base(const String &p_dockerfile);
	// Empty if the program runs on the base image, else a sentence that tells why not and what to do.
	static String check_glibc(const ElfInfo &p_elf, const Settings &p_settings);

	static String make_dockerfile(const Settings &p_settings);
	static String make_dockerignore(const Settings &p_settings);
	static String make_compose(const Settings &p_settings);

	// Docker, or Podman if Docker is not installed. Returns the command name or an empty string and sets r_problem.
	static String find_tool(String &r_problem);
	// Builds the image in p_dir and starts the program once with --version as a smoke test. Returns an empty
	// string on success, else the error text. r_log gets the output of the build tool (no secrets are in it).
	static String build_image(const String &p_tool, const String &p_dir, const Settings &p_settings, const ElfInfo &p_elf, String &r_log);
};
