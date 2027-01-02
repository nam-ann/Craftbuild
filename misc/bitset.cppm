export module misc.bitset;

import std;
import misc.number;

using namespace std::literals;

export class bitset {
	std::vector<u64> data;

public:
	constexpr bitset() = default;
	constexpr bitset(std::initializer_list<u64> list) { for (auto i : list) insert(i); }
	constexpr bitset(std::vector<u64> const& vec) : data(vec) {}
	constexpr bitset(bitset const&) = default;
	constexpr bitset(bitset&&) = default;

	auto operator=(bitset const&) -> bitset& = default;
	auto operator=(bitset&&) -> bitset& = default;

	auto insert(usize val) -> void {
		auto const word_idx = val >> 6;
		auto const bit_idx = val & 63;

		if (word_idx >= data.size()) data.resize(word_idx + 1);

		data[word_idx] |= 1ull << bit_idx;
	}

	auto insert_range(std::ranges::range auto const& range) -> void {
		for (auto const val : range) insert(val);
	}

	auto contains(usize val) const -> bool {
		auto const word_idx = val >> 6;
		auto const bit_idx = val & 63;

		if (word_idx >= data.size()) return false;
		return bool(data[word_idx] & (1ull << bit_idx));
	}

	auto size() const noexcept -> usize {
		auto count = 0uz;
		for (auto const& word : data) count += std::popcount(word);
		return count;
	}

	auto empty() const noexcept -> bool { return data.empty(); }
	auto swap(bitset& other) noexcept -> void { data.swap(other.data); }

	explicit operator bool() const noexcept { return not data.empty(); }

	struct Sentinel final {};
	struct Iterator final {
		using difference_type = std::ptrdiff_t;
		using value_type = usize;
		using iterator_concept = std::input_iterator_tag;

		bitset const* bs = nullptr;
		usize word_idx = 0;
		usize cur_word = 0;

		constexpr Iterator() = default;
		constexpr Iterator(bitset const& b) : bs(&b) {
			if (b.data.empty()) bs = nullptr;

			while (word_idx < b.data.size()) {
				if (b.data[word_idx] != 0) {
					cur_word = b.data[word_idx];
					return;
				}
				++word_idx;
			}

			bs = nullptr;
		}

		auto operator*() const -> usize {
			constexpr auto bits = sizeof cur_word * 8;
			auto const bit_idx = usize(std::countr_zero(cur_word));

			return word_idx * bits + bit_idx;
		}

		auto operator++() -> Iterator& {
			if (not bs) return *this;

			if (word_idx < bs->data.size() and cur_word) {
				cur_word &= cur_word - 1;
				if (cur_word != 0) return *this;
				++word_idx;
			}

			while (word_idx < bs->data.size()) {
				cur_word = bs->data[word_idx];
				if (cur_word != 0) return *this;
				++word_idx;
			}

			bs = nullptr;
			return *this;
		}

		auto operator==(Sentinel const&) const -> bool { return not bs; }
	};

	auto begin() const -> Iterator { return Iterator(*this); }
	auto end()   const -> Sentinel { return Sentinel(); }
};