// Standalone model of the lock-free ObjectDB lookup (core/object/object.h and object.cpp, PR 1016): same bit layout,
// same memory orders, same writer sequences, small chunks so the table grows all the time. Objects are never freed or
// reused, so a returned pointer says exactly which object it is and a wrong object can be detected.
//
//   g++ -O1 -g -std=c++17 -pthread objectdb_lockfree_model.cpp -o model && ./model 3          (expects wrong=0)
//   g++ ... -fsanitize=thread ...                                                              (expects no report)
//   g++ ... -DDELAY=1                                                                          (delays between the reads)
//   g++ ... -DDELAY=1 -DRECHECK=0                                                              (the second validator read
//                                                                                               removed: must report wrong>0)
// Standalone copy of the lock-free ObjectDB algorithm (object.h/.cpp of PR 1016) for stress testing under TSan
// and with artificial delays between the reads.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>
#ifndef RECHECK
#define RECHECK 1
#endif
#ifndef DELAY
#define DELAY 0
#endif
static const uint64_t VB = 39, VM = (1ull << VB) - 1, SB = 24, SM = (1ull << SB) - 1;
struct Obj {
	std::atomic<uint64_t> self_id{ 0 };
};
struct Spin {
	std::atomic<bool> l{ false };
	void lock() {
		for (;;) {
			bool e = false;
			if (l.compare_exchange_weak(e, true, std::memory_order_acquire, std::memory_order_relaxed)) {
				break;
			}
			while (l.load(std::memory_order_relaxed)) {
			}
		}
	}
	void unlock() { l.store(false, std::memory_order_release); }
};
struct Slot {
	std::atomic<uint64_t> meta;
	std::atomic<Obj *> object;
	uint64_t validator(std::memory_order o = std::memory_order_relaxed) const { return meta.load(o) & VM; }
	uint32_t next_free() const { return (meta.load(std::memory_order_relaxed) >> VB) & SM; }
	void set_next_free(uint32_t n) {
		uint64_t m = meta.load(std::memory_order_relaxed);
		m &= ~(SM << VB);
		m |= uint64_t(n) << VB;
		meta.store(m, std::memory_order_release);
	}
	void set_validator_and_ref(uint64_t v, bool r) {
		uint64_t m = meta.load(std::memory_order_relaxed);
		m &= (SM << VB);
		m |= v | (r ? (1ull << 63) : 0);
		meta.store(m, std::memory_order_release);
	}
};
static const uint32_t CB = 4, CS = 1 << CB, CM = CS - 1; // small chunks so growth happens constantly
static Spin spin;
static uint32_t slot_count = 0;
static std::atomic<uint32_t> slot_max{ 0 };
static std::atomic<Slot *> chunks[1 << (SB - CB)];
static uint64_t validator_counter = 0;
static Slot &get_slot(uint32_t s, std::memory_order o = std::memory_order_relaxed) {
	return chunks[s >> CB].load(o)[s & CM];
}
static void spin_delay(int n) {
	for (volatile int i = 0; i < n; i++) {
	}
}
static uint64_t add_instance(Obj *p) {
	spin.lock();
	if (slot_count == slot_max.load(std::memory_order_relaxed)) {
		uint32_t first = slot_max.load(std::memory_order_relaxed);
		Slot *c = (Slot *)malloc(sizeof(Slot) * CS);
		for (uint32_t i = 0; i < CS; i++) {
			new (&c[i]) Slot();
			c[i].object.store(nullptr, std::memory_order_relaxed);
			c[i].meta.store(uint64_t(first + i) << VB, std::memory_order_relaxed);
		}
		chunks[first >> CB].store(c, std::memory_order_release);
		slot_max.store(first + CS, std::memory_order_release);
	}
	uint32_t slot = get_slot(slot_count).next_free();
	Slot &s = get_slot(slot);
	validator_counter = (validator_counter + 1) & VM;
	if (!validator_counter) {
		validator_counter = 1;
	}
	uint64_t id = (validator_counter << SB) | slot;
	p->self_id.store(id, std::memory_order_relaxed);
	s.object.store(p, std::memory_order_release);
	s.set_validator_and_ref(validator_counter, false);
	slot_count++;
	spin.unlock();
	return id;
}
static void remove_instance(uint64_t id) {
	uint32_t slot = id & SM;
	spin.lock();
	Slot &s = get_slot(slot);
	slot_count--;
	get_slot(slot_count).set_next_free(slot);
	s.set_validator_and_ref(0, false);
	s.object.store(nullptr, std::memory_order_release);
	spin.unlock();
}
static Obj *get_instance(uint64_t id) {
	uint32_t slot = id & SM;
	if (slot >= slot_max.load(std::memory_order_acquire)) {
		return nullptr;
	}
	const Slot &s = get_slot(slot, std::memory_order_acquire);
	uint64_t v = (id >> SB) & VM;
	if (s.validator(std::memory_order_acquire) != v) {
		return nullptr;
	}
#if DELAY
	spin_delay(rand() & 255);
#endif
	Obj *o = s.object.load(std::memory_order_acquire);
#if DELAY
	spin_delay(rand() & 255);
#endif
#if RECHECK
	if (s.validator(std::memory_order_acquire) != v) {
		return nullptr;
	}
#endif
	return o;
}
// Objects are recycled, never freed, so a reader may look at the returned object safely.
static std::atomic<uint64_t> stop_flag{ 0 }, wrong{ 0 }, lookups{ 0 }, hits{ 0 };
struct Cell {
	std::atomic<uint64_t> id{ 0 };
};
static Cell cells[8];
static void writer() {
	std::vector<Obj *> pool, keep;
	uint32_t n = 0;
	unsigned seed = 1;
	while (!stop_flag.load()) {
		Cell &c = cells[n % 8];
		Obj *o = new Obj(); // never reused, so the returned pointer says which object it is
		uint64_t id = add_instance(o);
		c.id.store(id);
		spin_delay(rand_r(&seed) & 127);
		c.id.store(0);
		remove_instance(id);
		if ((n % 16) == 0 && keep.size() < 3000) {
			Obj *k = new Obj();
			add_instance(k);
			keep.push_back(k);
		}
		n++;
	}
}
static void reader() {
	uint32_t n = 0;
	while (!stop_flag.load()) {
		uint64_t id = cells[n++ % 8].id.load();
		if (!id) {
			continue;
		}
		Obj *r = get_instance(id);
		lookups++;
		if (r) {
			hits++;
			if (r->self_id.load(std::memory_order_relaxed) != id) {
				wrong++;
			}
		}
	}
}
int main(int argc, char **argv) {
	int secs = argc > 1 ? atoi(argv[1]) : 3;
	std::vector<std::thread> t;
	t.emplace_back(writer);
	for (int i = 0; i < 3; i++) {
		t.emplace_back(reader);
	}
	std::this_thread::sleep_for(std::chrono::seconds(secs));
	stop_flag = 1;
	for (auto &x : t) {
		x.join();
	}
	printf("RECHECK=%d DELAY=%d lookups=%llu hits=%llu wrong=%llu\n", RECHECK, DELAY, (unsigned long long)lookups, (unsigned long long)hits, (unsigned long long)wrong);
	return wrong != 0;
}
