/**************************************************************************/
/*  test_dedicated_server_docker.cpp                                      */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_dedicated_server_docker)

#ifdef TOOLS_ENABLED

#include "editor/export/dedicated_server_docker.h"

namespace TestDedicatedServerDocker {

// A tiny 64-bit ELF header followed by the version strings that a program would carry in its dynamic string table.
static Vector<uint8_t> _fake_elf(int p_machine, const String &p_strings) {
	Vector<uint8_t> bytes;
	bytes.resize(64);
	bytes.fill(0);
	bytes.write[0] = 0x7f;
	bytes.write[1] = 'E';
	bytes.write[2] = 'L';
	bytes.write[3] = 'F';
	bytes.write[4] = 2; // 64-bit
	bytes.write[5] = 1; // little endian
	bytes.write[18] = p_machine & 0xff;
	bytes.write[19] = (p_machine >> 8) & 0xff;
	const CharString text = p_strings.utf8();
	for (int i = 0; i < text.length(); i++) {
		bytes.push_back((uint8_t)text[i]);
	}
	return bytes;
}

TEST_CASE("[Editor][DedicatedServerDocker] Ports") {
	String error;
	Vector<DedicatedServerDocker::Port> ports = DedicatedServerDocker::parse_ports("7777/udp, 8080/TCP 7777 9000", error);
	CHECK(error.is_empty());
	REQUIRE(ports.size() == 3); // The second 7777 (UDP by default) is the same port.
	CHECK(ports[0].number == 7777);
	CHECK(ports[0].protocol == "udp");
	CHECK(ports[1].number == 8080);
	CHECK(ports[1].protocol == "tcp");
	CHECK(ports[2].number == 9000);
	CHECK(ports[2].protocol == "udp");

	ERR_PRINT_OFF;
	CHECK(DedicatedServerDocker::parse_ports("", error).is_empty());
	CHECK_FALSE(error.is_empty());
	CHECK(DedicatedServerDocker::parse_ports("70000/udp", error).is_empty());
	CHECK_FALSE(error.is_empty());
	CHECK(DedicatedServerDocker::parse_ports("80/sctp", error).is_empty());
	CHECK_FALSE(error.is_empty());
	CHECK(DedicatedServerDocker::parse_ports("abc", error).is_empty());
	CHECK_FALSE(error.is_empty());
	ERR_PRINT_ON;
}

TEST_CASE("[Editor][DedicatedServerDocker] Image names") {
	CHECK(DedicatedServerDocker::sanitize_image("My Game Server", "x") == "my-game-server");
	CHECK(DedicatedServerDocker::sanitize_image("Ghcr.io/Noa/Arena:V1.2", "x") == "ghcr.io/noa/arena:V1.2");
	CHECK(DedicatedServerDocker::sanitize_image("localhost:5000/arena", "x") == "localhost:5000/arena");
	CHECK(DedicatedServerDocker::sanitize_image("  ", "My Fallback") == "my-fallback");
	CHECK(DedicatedServerDocker::sanitize_image("!!!", "") == "game-server");
	CHECK(DedicatedServerDocker::sanitize_image("arena--", "x") == "arena");
}

TEST_CASE("[Editor][DedicatedServerDocker] ELF scan") {
	DedicatedServerDocker::ElfInfo x86 = DedicatedServerDocker::scan_elf(_fake_elf(62, "libc.so.6|GLIBC_2.2.5|GLIBC_2.38|GLIBC_2.17|GLIBC_PRIVATE"));
	CHECK(x86.valid);
	CHECK(x86.arch == "x86_64");
	CHECK(x86.glibc_major == 2);
	CHECK(x86.glibc_minor == 38);
	CHECK(DedicatedServerDocker::platform_for_arch(x86.arch) == "linux/amd64");

	DedicatedServerDocker::ElfInfo arm = DedicatedServerDocker::scan_elf(_fake_elf(183, "GLIBC_2.17"));
	CHECK(arm.valid);
	CHECK(arm.arch == "arm64");
	CHECK(arm.glibc_minor == 17);
	CHECK(DedicatedServerDocker::platform_for_arch(arm.arch) == "linux/arm64");

	CHECK_FALSE(DedicatedServerDocker::scan_elf(_fake_elf(40, "GLIBC_2.17")).valid); // 32-bit ARM
	Vector<uint8_t> text;
	text.push_back('M');
	text.push_back('Z');
	CHECK_FALSE(DedicatedServerDocker::scan_elf(text).valid); // Not an ELF file (a Windows .exe, say).
	CHECK(DedicatedServerDocker::scan_elf(_fake_elf(62, "nothing here")).glibc_major == 0);
}

TEST_CASE("[Editor][DedicatedServerDocker] glibc check against the base image") {
	DedicatedServerDocker::Settings settings;
	settings.base_image = DedicatedServerDocker::get_default_base(false);
	DedicatedServerDocker::ElfInfo elf = DedicatedServerDocker::scan_elf(_fake_elf(62, "GLIBC_2.38"));
	CHECK(DedicatedServerDocker::check_glibc(elf, settings).is_empty());

	elf = DedicatedServerDocker::scan_elf(_fake_elf(62, "GLIBC_2.43"));
	const String message = DedicatedServerDocker::check_glibc(elf, settings);
	CHECK(message.contains("2.43"));
	CHECK(message.contains("2.41"));

	settings.csharp = true;
	settings.base_image = DedicatedServerDocker::get_default_base(true);
	elf = DedicatedServerDocker::scan_elf(_fake_elf(62, "GLIBC_2.40"));
	CHECK_FALSE(DedicatedServerDocker::check_glibc(elf, settings).is_empty()); // Ubuntu 24.04 has 2.39.

	settings.base_image = "ubuntu:rolling"; // Own base: unknown glibc, nothing to say before the build.
	CHECK(DedicatedServerDocker::check_glibc(elf, settings).is_empty());
}

TEST_CASE("[Editor][DedicatedServerDocker] Automatic base image") {
	const String small_base = DedicatedServerDocker::get_default_base(false);
	CHECK(DedicatedServerDocker::choose_base(DedicatedServerDocker::scan_elf(_fake_elf(62, "GLIBC_2.38")), false) == small_base);
	CHECK(DedicatedServerDocker::choose_base(DedicatedServerDocker::scan_elf(_fake_elf(62, "GLIBC_2.41")), false) == small_base);
	CHECK(DedicatedServerDocker::choose_base(DedicatedServerDocker::scan_elf(_fake_elf(62, "GLIBC_2.44")), false) == String(DedicatedServerDocker::BASE_NEWER_GLIBC));
	// C# keeps its own base (the .NET runtime brings what it needs; a different distribution is the developer's choice).
	CHECK(DedicatedServerDocker::choose_base(DedicatedServerDocker::scan_elf(_fake_elf(62, "GLIBC_2.44")), true) == DedicatedServerDocker::get_default_base(true));
	// Not a program we can read: the default, the export reports the problem.
	CHECK(DedicatedServerDocker::choose_base(DedicatedServerDocker::ElfInfo(), false) == small_base);
	// What the generated Dockerfile says about its base.
	DedicatedServerDocker::Settings settings;
	settings.name = "game";
	settings.image = "game";
	settings.base_image = String(DedicatedServerDocker::BASE_NEWER_GLIBC);
	CHECK(DedicatedServerDocker::get_dockerfile_base(DedicatedServerDocker::make_dockerfile(settings)) == "ubuntu:rolling");
	CHECK(DedicatedServerDocker::get_dockerfile_base("# comment\nFROM --platform=linux/amd64 debian:stable-slim AS runtime\n") == "debian:stable-slim");
	CHECK(DedicatedServerDocker::get_dockerfile_base("RUN true\n").is_empty());
}

TEST_CASE("[Editor][DedicatedServerDocker] Generated files") {
	DedicatedServerDocker::Settings settings;
	settings.project = "Arena";
	settings.exe = "arena.x86_64";
	settings.name = "arena";
	settings.image = "arena:1";
	settings.base_image = DedicatedServerDocker::get_default_base(false);
	String error;
	settings.ports = DedicatedServerDocker::parse_ports("7777/udp, 8080/tcp", error);

	const String dockerfile = DedicatedServerDocker::make_dockerfile(settings);
	CHECK(dockerfile.contains("FROM busybox:stable-glibc\n"));
	CHECK(dockerfile.contains("EXPOSE 7777/udp 8080/tcp\n"));
	CHECK(dockerfile.contains("ENTRYPOINT [\"/app/arena.x86_64\", \"--\", \"--server\"]"));
	CHECK(dockerfile.contains("USER 10001:10001\n"));
	CHECK(dockerfile.contains("SERVER_PORT=7777"));
	CHECK(dockerfile.contains("STOPSIGNAL SIGTERM"));
	CHECK(dockerfile.contains("HEALTHCHECK"));
	CHECK_FALSE(dockerfile.contains("DOTNET_"));
	CHECK_FALSE(dockerfile.contains("\nRUN ")); // No RUN step: an arm64 image must build on an x86_64 computer.
	CHECK_FALSE(dockerfile.contains("PASSWORD=")); // Never a secret in the file.

	settings.csharp = true;
	settings.base_image = DedicatedServerDocker::get_default_base(true);
	CHECK(DedicatedServerDocker::make_dockerfile(settings).contains("DOTNET_EnableDiagnostics=0"));
	CHECK(DedicatedServerDocker::make_dockerfile(settings).contains("FROM mcr.microsoft.com/dotnet/runtime-deps:"));

	const String ignore = DedicatedServerDocker::make_dockerignore(settings);
	CHECK(ignore.contains("\nserver.cfg\n")); // Settings and secrets stay out of the image.
	CHECK(ignore.contains("\n.env\n"));

	const String compose = DedicatedServerDocker::make_compose(settings);
	CHECK(compose.contains("      - \"7777:7777/udp\"\n"));
	CHECK(compose.contains("      - \"8080:8080/tcp\"\n"));
	CHECK(compose.contains("read_only: true"));
	CHECK(compose.contains("# - ./server.cfg:/app/server.cfg:ro")); // Offered, but off: Docker Desktop refuses folders that are not shared.
	CHECK_FALSE(compose.contains("\n      - ./server.cfg"));
	CHECK(compose.contains("image: arena:1"));
}

} // namespace TestDedicatedServerDocker

#endif // TOOLS_ENABLED
