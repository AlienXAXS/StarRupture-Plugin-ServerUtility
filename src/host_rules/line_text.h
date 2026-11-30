#pragma once

#include <string>
#include <vector>

// Text that goes into a log line, an error or an RCON reply.
namespace LineText
{
	// No line breaks or control characters (C0, DEL, and the Unicode line breaks
	// U+0085, U+2028 and U+2029), so a name or reason cannot start a line of its
	// own. Each one becomes one space.
	inline std::string OneLine(const std::string& s)
	{
		std::string out;
		out.reserve(s.size());
		for (size_t i = 0; i < s.size(); ++i)
		{
			const unsigned char c = static_cast<unsigned char>(s[i]);
			if (c < 0x20 || c == 0x7F)
				out += ' ';
			else if (c == 0xC2 && i + 1 < s.size() && static_cast<unsigned char>(s[i + 1]) == 0x85)
			{
				out += ' ';
				++i;
			}
			else if (c == 0xE2 && i + 2 < s.size() && static_cast<unsigned char>(s[i + 1]) == 0x80 &&
			         (static_cast<unsigned char>(s[i + 2]) == 0xA8 || static_cast<unsigned char>(s[i + 2]) == 0xA9))
			{
				out += ' ';
				i += 2;
			}
			else
				out += s[i];
		}
		return out;
	}

	// At most maxBytes, cut on a UTF-8 boundary, with "..." where it was cut.
	inline std::string Clip(const std::string& s, size_t maxBytes)
	{
		if (s.size() <= maxBytes || maxBytes < 4) return s;
		size_t n = maxBytes - 3;
		while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
		return s.substr(0, n) + "...";
	}

	// An RCON packet holds 4096 bytes. A reply stays under kMaxReply: each line is cut
	// to kMaxLine and a list stops with "... and M more" when the next line would not fit.
	constexpr size_t kMaxReply = 3800;
	constexpr size_t kMaxLine  = 120;

	// Adds one line (cut to kMaxLine) when it fits under limit; false when it does not.
	inline bool AddLine(std::string& out, const std::string& line, size_t limit = kMaxReply)
	{
		const std::string cut = Clip(OneLine(line), kMaxLine);
		if (out.size() + cut.size() + 1 > limit) return false;
		out += cut + "\n";
		return true;
	}

	// Lines of a list go in while they fit under limit; the rest are counted as "... and M more".
	inline void AddList(std::string& out, const std::vector<std::string>& lines, size_t limit)
	{
		for (size_t i = 0; i < lines.size(); ++i)
			if (!AddLine(out, lines[i], limit))
			{
				out += "  ... and " + std::to_string(lines.size() - i) + " more\n";
				return;
			}
	}

	// The room left under kMaxReply once reserved bytes (a notice that must be shown) are set aside.
	inline size_t ReplyRoom(size_t reserved) { return reserved < kMaxReply ? kMaxReply - reserved : 0; }
}
