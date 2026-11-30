#pragma once

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

// Taking one word off the front of a console command's arguments. A word ends
// at a space, except inside double quotes, so a mod name with a space is typed
// as "Best Builder" or "Best Builder.feature". The quotes are not part of the
// word. A mod name cannot hold a quote, so there is nothing to escape for
// one; a feature id can, and cannot be typed here.
namespace WordSplit
{
	inline std::string TakeWord(std::string& rest)
	{
		const size_t a = rest.find_first_not_of(' ');
		if (a == std::string::npos) { rest.clear(); return {}; }

		std::string word;
		bool quoted = false;
		size_t i = a;
		for (; i < rest.size(); ++i)
		{
			const char c = rest[i];
			if (c == '"') quoted = !quoted;
			else if (c == ' ' && !quoted) break;
			else word += c;
		}
		rest.erase(0, i);
		const size_t b = rest.find_first_not_of(' ');
		rest.erase(0, b == std::string::npos ? rest.size() : b);
		return word;
	}

	// The words of a command as the mod loader hands them over. Its tokenizer drops
	// double quotes, so a quoted name with a space arrives as one argument. A loader
	// that kept the quotes would split it into pieces that carry them; those are put
	// back together here, so the same code reads both.
	using Args = std::vector<std::string>;

	// The next word from argv, starting at argv[i]; i moves past it. An argument that
	// opens a quote it does not close takes the following ones, up to the closing
	// quote. The quotes are not part of the word.
	inline std::string TakeArg(const Args& argv, size_t& i)
	{
		if (i >= argv.size()) return {};
		std::string text = argv[i++];
		auto quotes = [](const std::string& s) { return std::count(s.begin(), s.end(), '"'); };
		while (quotes(text) % 2 == 1 && i < argv.size())
			text += ' ' + argv[i++];
		text.erase(std::remove(text.begin(), text.end(), '"'), text.end());
		return text;
	}

	// The rest of argv as "<name...> <last>": the last word, and the words before it
	// joined with spaces. False when there are fewer than two words. A name with a
	// space works quoted or not.
	inline bool NameAndLast(const Args& argv, size_t i, std::string& name, std::string& last)
	{
		std::vector<std::string> words;
		while (i < argv.size()) words.push_back(TakeArg(argv, i));
		if (words.size() < 2) return false;
		last = words.back();
		words.pop_back();
		name.clear();
		for (const std::string& w : words) name += (name.empty() ? "" : " ") + w;
		return true;
	}

	// Everything from argv[i] on, joined with single spaces and otherwise as typed:
	// the text of a message or a label.
	inline std::string RestText(const Args& argv, size_t i)
	{
		std::string out;
		for (; i < argv.size(); ++i)
		{
			if (!out.empty()) out += ' ';
			out += argv[i];
		}
		return out;
	}

	// The flags of `player set`, as one text for the flag parser: an argument with a
	// space in it (sections=Best Builder.x;Other.y) is quoted again so it stays one
	// word there. label= takes the rest of the line as it is.
	inline std::string FlagsText(const Args& argv, size_t i)
	{
		std::string out;
		for (; i < argv.size(); ++i)
		{
			const std::string& a = argv[i];
			if (!out.empty()) out += ' ';
			if (a.size() >= 6 && _strnicmp(a.c_str(), "label=", 6) == 0)
				return out + RestText(argv, i);
			const size_t space = a.find(' ');
			if (space == std::string::npos || a.find('"') != std::string::npos)
			{
				out += a;
				continue;
			}
			const size_t eq = a.find('=');
			if (eq != std::string::npos && eq < space)
				out += a.substr(0, eq + 1) + '"' + a.substr(eq + 1) + '"';
			else
				out += '"' + a + '"';
		}
		return out;
	}

	// "<name>=a;b" for a flags text, or <name>="a b.x;c" when a key holds a
	// space so it stays one word; empty when there are no keys.
	inline std::string SectionsFlag(const char* name, const std::vector<std::string>& keys)
	{
		std::string list;
		for (const std::string& s : keys)
		{
			if (!list.empty()) list += ';';
			list += s;
		}
		if (list.empty()) return std::string();
		return std::string(name) + "=" + (list.find(' ') == std::string::npos ? list : "\"" + list + "\"");
	}
}
