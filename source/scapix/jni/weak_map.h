/*
	scapix/jni/weak_map.h

	Copyright (c) 2019-2026 Boris Rasin (boris@scapix.com)
*/

#ifndef SCAPIX_JNI_WEAK_MAP_H
#define SCAPIX_JNI_WEAK_MAP_H

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <scapix/jni/compare.h>
#include <scapix/jni/ref.h>

namespace scapix::jni {

// weak_map
//
// Associates C++ values with Java objects (by identity), without keeping Java objects alive:
//
// weak_map<JavaClass, value_type> map;
// value_type& value = map.try_emplace(obj, args...).first;
//
// Reference to a value is valid while its Java object is alive (and value is not erased).
// Value should not own a reference which keeps its Java object alive: it would never be garbage collected.
//
// Values of garbage collected objects are destroyed by purge(). try_emplace() calls it each time the map doubles in size:
// if the map stops growing, call it yourself.
//
// Not synchronized, like standard containers.

template <object_type T, typename V>
class weak_map
{
public:

	weak_map() = default;
	weak_map(weak_map&&) = default;
	weak_map& operator = (weak_map&&) = default;

	// Null if not found.

	[[nodiscard]] V* find(ref<T> obj)
	{
		auto i = find_entry(map, obj, hash(obj));
		return i != map.end() ? &i->second.value : nullptr;
	}

	[[nodiscard]] const V* find(ref<T> obj) const
	{
		auto i = find_entry(map, obj, hash(obj));
		return i != map.end() ? &i->second.value : nullptr;
	}

	// Existing value and false, or new value V(args...) and true. obj must not be null.

	template <typename ...Args>
	std::pair<V&, bool> try_emplace(ref<T> obj, Args&&... args)
	{
		assert(obj);
		const std::size_t h = hash(obj);

		if (auto i = find_entry(map, obj, h); i != map.end())
			return { i->second.value, false };

		if (map.size() >= purge_size)
		{
			purge();
			purge_size = (std::max)(min_purge_size, map.size() * 2);
		}

		auto i = map.emplace(std::piecewise_construct, std::forward_as_tuple(h), std::forward_as_tuple(obj, std::forward<Args>(args)...));
		return { i->second.value, true };
	}

	// False if not found.

	bool erase(ref<T> obj)
	{
		auto i = find_entry(map, obj, hash(obj));

		if (i == map.end())
			return false;

		map.erase(i);
		return true;
	}

	// Destroys values of garbage collected objects, returns their number.

	std::size_t purge() { return std::erase_if(map, [](const auto& x) { return x.second.key.expired(); }); }

	// Including garbage collected objects, until purge().

	[[nodiscard]] std::size_t size() const noexcept { return map.size(); }

private:

	struct entry
	{
		template <typename ...Args>
		explicit entry(ref<T> obj, Args&&... args) : key(obj.new_weak()), value(std::forward<Args>(args)...) {}

		weak_ref<T> key;
		V value;
	};

	static auto find_entry(auto& map, ref<T> obj, std::size_t h)
	{
		auto [first, last] = map.equal_range(h);
		auto i = std::find_if(first, last, [&](const auto& x) { return obj && x.second.key.refers_to(obj); });
		return i != last ? i : map.end();
	}

	static constexpr ref_identity_hash<T> hash = {};
	static constexpr std::size_t min_purge_size = 64;

	std::unordered_multimap<std::size_t, entry> map; // by identity hash
	std::size_t purge_size = min_purge_size;

};

} // namespace scapix::jni

#endif // SCAPIX_JNI_WEAK_MAP_H
