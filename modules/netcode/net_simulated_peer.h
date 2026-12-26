/**************************************************************************/
/*  net_simulated_peer.h                                                  */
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

#include "core/templates/hash_map.h"
#include "core/templates/local_vector.h"
#include "scene/main/multiplayer_peer.h"

// Wraps another multiplayer peer and makes the connection worse on purpose: delay, jitter, packet loss, duplicates.
// For testing how a game feels on a bad connection without leaving the editor.
class NetSimulatedPeer : public MultiplayerPeer {
	GDCLASS(NetSimulatedPeer, MultiplayerPeer);

	struct Held {
		uint64_t release_usec = 0;
		PackedByteArray data;
		int from = 0;
		TransferMode mode = TRANSFER_MODE_RELIABLE;
		int channel = 0;
		uint64_t order = 0;
	};

	struct Comparator {
		bool operator()(const Held &p_a, const Held &p_b) const {
			return p_a.release_usec == p_b.release_usec ? p_a.order < p_b.order : p_a.release_usec < p_b.release_usec;
		}
	};

	Ref<MultiplayerPeer> peer;
	double latency = 0.0;
	double jitter = 0.0;
	double loss = 0.0;
	double duplicate = 0.0;
	bool enabled = true;

	LocalVector<Held> held;
	LocalVector<Held> ready; // Packets that may be read now, oldest first.
	Held current;
	uint64_t counter = 0;
	HashMap<uint64_t, uint64_t> last_release; // Per (peer, channel) stream: keeps ordered packets in order.
	uint64_t rng_state = 0x9E3779B97F4A7C15ULL;

	int64_t stat_delivered = 0;
	int64_t stat_dropped = 0;
	int64_t stat_duplicated = 0;

	double _random();
	void _on_peer_connected(int p_id);
	void _on_peer_disconnected(int p_id);
	void _pull_from_peer();
	void _release_due();

protected:
	static void _bind_methods();

public:
	void set_peer(const Ref<MultiplayerPeer> &p_peer);
	Ref<MultiplayerPeer> get_peer() const { return peer; }
	void set_latency(double p_seconds);
	double get_latency() const { return latency; }
	void set_jitter(double p_seconds);
	double get_jitter() const { return jitter; }
	void set_loss(double p_ratio);
	double get_loss() const { return loss; }
	void set_duplicate(double p_ratio);
	double get_duplicate() const { return duplicate; }
	void set_enabled(bool p_enabled);
	bool is_enabled() const { return enabled; }
	void set_random_seed(int64_t p_seed);
	Dictionary get_statistics() const;
	// Wraps the peer if the project settings netcode/simulation/* ask for a bad connection (debug builds only).
	static Ref<MultiplayerPeer> wrap_with_project_settings(const Ref<MultiplayerPeer> &p_peer);
	// False for a peer that was just removed or kicked: it can still be in the list of peers of the multiplayer API (until
	// the connection is closed completely, or for ever after a kick at once), but ENet refuses to send to it and prints an
	// error for every packet. Peers of other kinds count as connected.
	static bool can_send_to(const Ref<MultiplayerPeer> &p_peer, int p_id);

	// PacketPeer
	virtual Error get_packet(const uint8_t **r_buffer, int &r_buffer_size) override;
	virtual Error put_packet(const uint8_t *p_buffer, int p_buffer_size) override;
	virtual int get_available_packet_count() const override;
	virtual int get_max_packet_size() const override;

	// MultiplayerPeer
	virtual void set_transfer_channel(int p_channel) override;
	virtual int get_transfer_channel() const override;
	virtual void set_transfer_mode(TransferMode p_mode) override;
	virtual TransferMode get_transfer_mode() const override;
	virtual void set_refuse_new_connections(bool p_enable) override;
	virtual bool is_refusing_new_connections() const override;
	virtual bool is_server_relay_supported() const override;
	virtual void set_target_peer(int p_peer_id) override;
	virtual int get_packet_peer() const override;
	virtual TransferMode get_packet_mode() const override;
	virtual int get_packet_channel() const override;
	virtual void disconnect_peer(int p_peer, bool p_force = false) override;
	virtual bool is_server() const override;
	virtual void poll() override;
	virtual void close() override;
	virtual int get_unique_id() const override;
	virtual ConnectionStatus get_connection_status() const override;

	NetSimulatedPeer() {}
};
