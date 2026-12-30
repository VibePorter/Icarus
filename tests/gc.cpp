#include "cdcScript/GCObject.h"
#include "cdcScript/GarbageCollector.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace cdc;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::abort(); } } while (0)

static int live, finalized, marked;
struct Thing : GCObject {
    Thing* next = nullptr;
    Thing() { ++live; }
    ~Thing() override { --live; }
    void MarkChildren() override { ++marked; GCMark(next); }
    void Finalize() override { ++finalized; }
};
using Root = GCPtr<Thing>;

static GarbageCollector& gc() { return *GarbageCollector::s_instance; }
static bool counts(int expected) { return live == expected && gc().NumObjects() == expected; }
static void step(int objects) { gc().StartCollection(); gc().Update(objects); }

static void roots() {
    {
        Root a(new Thing), b(a), c;
        new Thing; // garbage
        c = b;
        gc().Collect();
        CHECK(counts(1) && finalized == 1);
        a = nullptr;
        b = new Thing; // the first is still held by c
        gc().Collect();
        CHECK(counts(2));
        c = c;
        c = b;
        gc().Collect();
        CHECK(counts(1));
    }
    gc().Collect();
    CHECK(counts(0));
}

static void children() {
    {
        // A cycle is visited once and freed as a whole
        Root root(new Thing);
        root.Get()->next = new Thing;
        root.Get()->next->next = root.Get();
        marked = 0;
        GarbageCollector::s_instance->StartCollection();
        gc().Update(100);
        CHECK(counts(2) && marked == 2);

        // More objects than the mark stack holds
        std::vector<Thing*> chains;
        for (int i = 0; i < 1500; ++i) {
            auto* t = new Thing;
            t->next = root.Get()->next;
            root.Get()->next = t;
        }
        gc().Collect();
        CHECK(counts(1502));
    }
    gc().Collect();
    CHECK(counts(0));
}

static void overflow() {
    // One object with far more children than the mark stack holds
    struct Wide : Thing {
        std::vector<Thing*> all;
        void MarkChildren() override { for (auto* t : all) GCMark(t); }
    };
    {
        auto* wide = new Wide;
        Root root(wide);
        for (int i = 0; i < 1300; ++i) {
            wide->all.push_back(new Thing);
            wide->all.back()->next = new Thing; // only reachable through a child
        }
        gc().Collect();
        CHECK(counts(2601));
    }
    gc().Collect();
    CHECK(counts(0));
}

static void grow() {
    // The pool starts with 7168 nodes, of which the first is reserved
    for (int pass = 0; pass < 3; ++pass) {
        std::vector<Root> kept;
        for (int i = 0; i < 20000; ++i) {
            auto* t = new Thing;
            if (i % 3 == 0) kept.emplace_back(t);
        }
        CHECK(counts(20000));
        gc().Collect();
        CHECK(counts(6667));
        for (size_t i = 0; i < kept.size(); i += 2) kept[i] = nullptr;
        for (int i = 0; i < 5000; ++i) new Thing; // into the holes
        gc().Collect();
        CHECK(counts(3333));
        kept.clear();
        gc().Collect();
        CHECK(counts(0));
    }
}

// As the game does it: a few objects per frame, while others come and go
static void incremental() {
    unsigned random = 1;
    auto next = [&](unsigned n) { return (random = random * 1103515245 + 12345) / 65536 % n; };
    {
        std::vector<Root> kept(300);
        for (int frame = 0; frame < 20000; ++frame) {
            for (unsigned i = next(4); i; --i) {
                auto& root = kept[next(unsigned(kept.size()))];
                if (next(3)) root = new Thing; else root = nullptr;
            }
            step(1 + next(60));
            CHECK(live == gc().NumObjects() && live < 1000);
        }
        int roots = 0;
        for (auto& root : kept) roots += root.Get() != nullptr;
        gc().Collect();
        CHECK(counts(roots));
    }
    // What the last root leaves is gone after a few frames that each may visit all objects
    for (int frame = 0; frame < 5; ++frame) step(live > 50 ? live : 50);
    CHECK(counts(0));
}

int main() {
    GarbageCollector::Create();
    CHECK(counts(0));
    roots();
    children();
    overflow();
    grow();
    incremental();
    {
        Root root(new Thing);
        CHECK(!GarbageCollector::Destroy()); // still in use
    }
    CHECK(GarbageCollector::Destroy() && !live && !GarbageCollector::s_instance);
    std::printf("%zu-bit garbage collection passed\n", sizeof(void*) * 8);
}
