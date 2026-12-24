// Constructors, destructors and functions that look like them. The names are in
// the .map, so the expected results aren't written down anywhere.

#include <functional>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#if defined(_MSC_VER)
#define EXPORT extern "C" __declspec(dllexport)
#define NOINLINE __declspec(noinline)
#else
#define EXPORT extern "C" __attribute__((visibility("default")))
#define NOINLINE __attribute__((noinline))
#endif

volatile int g_sink;
void* volatile g_object;

namespace traps {

// ---- plain hierarchy, nothing inlined

class Base {
public:
	NOINLINE Base() { g_sink = 1; }
	NOINLINE explicit Base(int n) : value(n) {}
	NOINLINE Base(const Base& o) : value(o.value + 1) {}
	NOINLINE virtual ~Base() { g_sink = value; }
	NOINLINE virtual int id() const { return value; }
	int value = 10;
};

class Middle : public Base {
public:
	NOINLINE Middle() : Base(2) { g_sink = 3; }
	NOINLINE Middle(const Middle& o) : Base(o), extra(o.extra) {}
	NOINLINE ~Middle() override { g_sink = extra; }
	NOINLINE int id() const override { return extra; }
	int extra = 20;
};

class Leaf : public Middle {
public:
	NOINLINE Leaf() { g_sink = 5; }
	NOINLINE Leaf(const char* s, int n) : name(s) { extra = n; }
	NOINLINE ~Leaf() override { g_sink = int(name.size()); }
	NOINLINE int id() const override { return int(name.size()); }
	std::string name;
};

// ---- the base constructor is inlined: two vtables stored in one function

class InlineBase {
public:
	InlineBase() { g_sink = 6; }
	virtual ~InlineBase() { g_sink = 7; }
	virtual int id() const { return 1; }
};

class OnInline : public InlineBase {
public:
	NOINLINE OnInline() { g_sink = 8; }
	NOINLINE ~OnInline() override { g_sink = 9; }
	int id() const override { return 2; }
};

// ---- an empty destructor: the store of its own vtable may disappear

class Empty : public Base {
public:
	NOINLINE Empty() : Base(30) {}
	int id() const override { return 31; }
};

// ---- functions that return objects by value: the address of the result is
// passed like `this`

NOINLINE Base make_base(int n) {
	Base b(n);
	b.value *= 2;
	return b;
}

NOINLINE OnInline make_on_inline() { return OnInline(); }
NOINLINE InlineBase make_inline_base() { return InlineBase(); }

class Factory {
public:
	virtual ~Factory() = default;
	NOINLINE virtual InlineBase create() const { return InlineBase(); }
	NOINLINE static InlineBase create_static(int n) {
		g_sink = n;
		return InlineBase();
	}
};

// ---- objects built in memory that exists already

NOINLINE void build_at(void* where) { new (where) InlineBase; }
NOINLINE Leaf* build_leaf_at(void* where) { return new (where) Leaf("at", 1); }
NOINLINE void destroy(InlineBase* p) { p->~InlineBase(); }

class Resettable : public InlineBase {
public:
	NOINLINE Resettable() { g_sink = 40; }
	// a method that destroys and rebuilds its own object
	NOINLINE void reset() {
		this->~Resettable();
		new (this) Resettable;
	}
	NOINLINE ~Resettable() override { g_sink = 41; }
};

// ---- reference counting: a virtual method that deletes its object

class Counted {
public:
	NOINLINE Counted() { g_sink = 50; }
	NOINLINE virtual void retain() { refs++; }
	NOINLINE virtual void release() {
		if (--refs == 0) delete this;
	}

protected:
	NOINLINE virtual ~Counted() { g_sink = 51; }
	int refs = 1;
};

class CountedFinal final : public Counted {
public:
	NOINLINE void release() override {
		if (--refs == 0) delete this; // the destructor may be inlined here
	}
	~CountedFinal() override { g_sink = 52; }
};

// ---- destructors that aren't virtual

class NonVirtual {
public:
	NOINLINE NonVirtual() { g_sink = 60; }
	NOINLINE ~NonVirtual() { g_sink = 61; }
	virtual int id() const { return 62; }
};

// ---- several bases, and virtual ones

class Second {
public:
	NOINLINE Second() { g_sink = 70; }
	NOINLINE virtual ~Second() { g_sink = 71; }
	virtual int second() const { return 72; }
	int s = 73;
};

class Both : public Base, public Second {
public:
	NOINLINE Both() { g_sink = 74; }
	NOINLINE ~Both() override { g_sink = 75; }
	int second() const override { return value; }
};

class VLeft : public virtual Base {
public:
	NOINLINE VLeft() { g_sink = 80; }
	NOINLINE ~VLeft() override { g_sink = 81; }
	int l = 1;
};

class VRight : public virtual Base {
public:
	NOINLINE VRight() { g_sink = 82; }
	NOINLINE ~VRight() override { g_sink = 83; }
	int r = 2;
};

class Diamond : public VLeft, public VRight {
public:
	NOINLINE Diamond() { g_sink = 84; }
	NOINLINE ~Diamond() override { g_sink = 85; }
	int id() const override { return l + r; }
};

// ---- members with vtables, one of them at the start

class Holder {
public:
	NOINLINE Holder() { g_sink = 90; }
	NOINLINE ~Holder() { g_sink = 91; }
	InlineBase first; // no vtable of its own: this is its member's
	Base second;
	std::function<int(int)> callback = [this](int n) { return n + tail; };
	int tail = 92;
};

class VirtualHolder : public InlineBase {
public:
	NOINLINE VirtualHolder() { g_sink = 93; }
	NOINLINE ~VirtualHolder() override { g_sink = 94; }
	Base a, b;
	std::unique_ptr<Base> owned = std::make_unique<Empty>();
};

// ---- constructors with more than one way out

class MayThrow : public Base {
public:
	NOINLINE explicit MayThrow(int n) : Base(n) {
		if (n > 100) throw std::runtime_error("too big");
		buffer.resize(size_t(n));
	}
	NOINLINE ~MayThrow() override {
		if (buffer.empty()) return;
		g_sink = buffer[0];
	}
	std::vector<int> buffer;
};

class Error : public std::runtime_error {
public:
	NOINLINE explicit Error(int c) : std::runtime_error("error"), code(c) {}
	int code;
};

// ---- merged by the linker: the code of both is the same

class SameA : public InlineBase {
public:
	NOINLINE ~SameA() override { g_sink = 99; }
};

class SameB : public InlineBase {
public:
	NOINLINE ~SameB() override { g_sink = 99; }
};

template <class T> NOINLINE void create_and_delete() {
	T* p = new T;
	g_object = p;
	delete p;
}

template <class T> NOINLINE void on_stack() {
	T object;
	g_object = &object;
}

} // namespace traps

using namespace traps;

EXPORT int entry(int n) {
	create_and_delete<Base>();
	create_and_delete<Middle>();
	create_and_delete<Leaf>();
	create_and_delete<OnInline>();
	create_and_delete<Empty>();
	create_and_delete<Resettable>();
	create_and_delete<NonVirtual>();
	create_and_delete<Both>();
	create_and_delete<Diamond>();
	create_and_delete<Holder>();
	create_and_delete<VirtualHolder>();
	create_and_delete<SameA>();
	create_and_delete<SameB>();
	on_stack<Middle>();
	on_stack<Leaf>();
	on_stack<OnInline>();
	on_stack<Both>();
	on_stack<Holder>();

	Base base = make_base(n);
	Base copy = base;
	Middle middle;
	Middle middle_copy = middle;
	OnInline on_inline = make_on_inline();
	InlineBase inline_base = make_inline_base();
	std::unique_ptr<Factory> factory(new Factory);
	InlineBase created = factory->create();
	InlineBase created2 = Factory::create_static(n);
	g_sink = copy.id() + middle_copy.id() + on_inline.id() + inline_base.id() +
			 created.id() + created2.id();

	alignas(16) char memory[sizeof(Leaf) + sizeof(InlineBase)];
	build_at(memory);
	destroy(reinterpret_cast<InlineBase*>(memory));
	build_leaf_at(memory)->~Leaf();

	Resettable resettable;
	resettable.reset();
	Counted* counted = n != 0 ? new Counted : new CountedFinal;
	counted->retain();
	counted->release();
	counted->release();

	try {
		MayThrow may_throw(n);
		g_sink = may_throw.id();
		if (n == 3) throw Error(n);
	} catch (const Error& e) { g_sink = e.code; } catch (const std::exception&) {
		g_sink = -1;
	}
	return g_sink;
}
