/**************************************************************************/
/*  test_rcon_client.cpp                                                  */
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

TEST_FORCE_LINK(test_rcon_client)

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_RCON_ENABLED

#include "modules/rcon/rcon_client.h"

namespace TestRCONClient {

TEST_CASE("[RCONClient] Unknown protocol is rejected without starting the network thread") {
	Ref<RCONClient> client;
	client.instantiate();

	for (int protocol : { -1, 2, 7, 64 }) {
		ERR_PRINT_OFF;
		const Error err = client->connect_to_server("127.0.0.1", 9, "password", (RCONClient::Protocol)protocol);
		ERR_PRINT_ON;
		CHECK(err != OK);
		CHECK(client->get_state() == RCONClient::STATE_DISCONNECTED);
	}
	client->disconnect_from_server();
}

} // namespace TestRCONClient

#endif // MODULE_RCON_ENABLED
