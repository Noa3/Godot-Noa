/**************************************************************************/
/*  os_externalstub.cpp                                                   */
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

#include "os_externalstub.h"

#include "core/config/project_settings.h"
#include "core/os/main_loop.h"
#include "main/main.h"
#include "servers/display/display_server.h"

#include <fcntl.h>
#include <unistd.h>

OS_ExternalStub::OS_ExternalStub() {
	// PORT: create the platform's audio and joypad drivers here. The stub has none: the engine falls back to the
	// dummy audio driver.
}

void OS_ExternalStub::initialize() {
	// PORT: file system roots, crash handler, system services.
	OS_Unix::initialize_core();
	print_line("[ExternalStub] This is the external platform TEMPLATE. Not implemented: display, rendering, audio output, input devices, user accounts, save data limits, suspend and resume, export. See docs/godot-noa/CONSOLES.md.");
}

void OS_ExternalStub::finalize() {
}

void OS_ExternalStub::delete_main_loop() {
	if (main_loop) {
		memdelete(main_loop);
	}
	main_loop = nullptr;
}

void OS_ExternalStub::set_main_loop(MainLoop *p_main_loop) {
	main_loop = p_main_loop;
}

MainLoop *OS_ExternalStub::get_main_loop() const {
	return main_loop;
}

String OS_ExternalStub::get_identifier() const {
	return "externalstub"; // PORT: the platform name that feature tags and OS.get_name() use.
}

String OS_ExternalStub::get_name() const {
	return "ExternalStub";
}

String OS_ExternalStub::get_distribution_name() const {
	return String();
}

String OS_ExternalStub::get_version() const {
	return String();
}

String OS_ExternalStub::get_unique_id() const {
	WARN_PRINT_ONCE("[ExternalStub] OS.get_unique_id() is not implemented.");
	return String();
}

void OS_ExternalStub::initialize_joypads() {
	// PORT: start the platform's controller backend and send its events to Input (joy_connection_changed, joypad
	// buttons and axes). The stub has no controllers.
	WARN_PRINT_ONCE("[ExternalStub] Controller input is not implemented.");
}

Error OS_ExternalStub::get_entropy(uint8_t *r_buffer, int p_bytes) {
	// PORT: use the platform's cryptographically safe random source.
	int fd = open("/dev/urandom", O_RDONLY);
	ERR_FAIL_COND_V(fd < 0, FAILED);
	int left = p_bytes;
	int ofs = 0;
	while (left > 0) {
		ssize_t ret = read(fd, r_buffer + ofs, left);
		if (ret <= 0) {
			close(fd);
			ERR_FAIL_V(FAILED);
		}
		left -= ret;
		ofs += ret;
	}
	close(fd);
	return OK;
}

void OS_ExternalStub::alert(const String &p_alert, const String &p_title) {
	// PORT: show a system dialog. The stub prints.
	print_line(vformat("[ExternalStub] %s: %s", p_title, p_alert));
}

bool OS_ExternalStub::_check_internal_feature_support(const String &p_feature) {
	// PORT: feature tags of the platform, for example its own name and the kind of device.
	return p_feature == "externalstub";
}

void OS_ExternalStub::run() {
	if (!main_loop) {
		return;
	}
	main_loop->initialize();
	while (true) {
		DisplayServer::get_singleton()->process_events();
		// PORT: poll the platform's input devices and system events (suspend, resume, user changes) here and report them
		// through Input and PlatformServices.
		if (Main::iteration()) {
			break;
		}
	}
	main_loop->finalize();
}
