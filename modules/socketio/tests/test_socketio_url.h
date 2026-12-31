/**************************************************************************/
/*  test_socketio_url.h                                                   */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             BLAZIUM ENGINE                             */
/*                          https://blazium.app                           */
/**************************************************************************/
/* Copyright (c) 2024-present Blazium Engine contributors.                */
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


#pragma once

#include "tests/test_macros.h"

#include "modules/socketio/socketio_client.h"

namespace TestSocketIOUrl {

TEST_CASE("[SocketIO] http and https addresses map to ws and wss") {
	CHECK_EQ(SocketIOClient::to_websocket_url("http://localhost:3000"), String("ws://localhost:3000"));
	CHECK_EQ(SocketIOClient::to_websocket_url("https://example.com/app"), String("wss://example.com/app"));
	CHECK_EQ(SocketIOClient::to_websocket_url("HTTP://Example.com"), String("ws://Example.com"));
	CHECK_EQ(SocketIOClient::to_websocket_url("  https://example.com "), String("wss://example.com"));
}

TEST_CASE("[SocketIO] ws and wss addresses stay as they are") {
	CHECK_EQ(SocketIOClient::to_websocket_url("ws://localhost:3000"), String("ws://localhost:3000"));
	CHECK_EQ(SocketIOClient::to_websocket_url("wss://example.com"), String("wss://example.com"));
	CHECK_EQ(SocketIOClient::to_websocket_url("localhost:3000"), String("localhost:3000"));
}

} // namespace TestSocketIOUrl
