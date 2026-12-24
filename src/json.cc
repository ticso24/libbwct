/*
 * Copyright (c) 2001,02,03,08,11,12 Bernd Walter Computer Technology
 * Copyright (c) 2008,11,12 FIZON GmbH
 * All rights reserved.
 *
 */

#include "bwct.h"

namespace bwct
{

	JSON::JSON()
	{
#ifdef WITH_VARIANT
		data = std::monostate();
#else
		str = NULL;
		array = NULL;
		aarray = NULL;
		type = Type::null;
#endif
	}

	JSON::JSON(const JSON& rh)
	{
#ifdef WITH_VARIANT
		data = rh.data;
#else
		str = NULL;
		array = NULL;
		aarray = NULL;

		try {
			type = rh.type;
			switch(type) {
			case Type::string:
			case Type::number:
				str = new String;
				*str = *rh.str;
				break;
			case Type::boolean:
				bool_state = rh.bool_state;
				break;
			case Type::array:
				array = new Array<JSON>;
				*array = *rh.array;
				break;
			case Type::object:
				aarray = new AArray<JSON>;
				*aarray = *rh.aarray;
				break;
			case Type::null:
				break;
			}
		} catch (...) {
			clear();
			throw;
		}
#endif
	}

	JSON::JSON(JSON&& rh) noexcept
	{
#ifdef WITH_VARIANT
		data = std::move(rh.data);
#else
		str = NULL;
		array = NULL;
		aarray = NULL;

		type = rh.type;
		switch(type) {
		case Type::string:
		case Type::number:
			str = rh.str;
			rh.str = NULL;
			break;
		case Type::boolean:
			bool_state = rh.bool_state;
			break;
		case Type::array:
			array = rh.array;
			rh.array = NULL;
			break;
		case Type::object:
			aarray = rh.aarray;
			rh.aarray = NULL;
			break;
		case Type::null:
			break;
		}
#endif
	}

	JSON::~JSON() noexcept
	{
#ifndef WITH_VARIANT
		clear();
#endif
	}

	bool
	JSON::parse(const String& json, int64_t maxdepth)
	{
		if (json.empty()) {
			return false;
		}
		Parserargs args(json);
		args.maxdepth = maxdepth;
		iparse(args);
		// must be a real check, cassert is gone in release builds
		if (args.parserpos != (int64_t)json.length()) {
			TError(parseerrormsg("unexpected data after JSON value", args));
		}
		return true;
	}

	String
	JSON::parseerrormsg(const char* msg, Parserargs& args) const
	{
		String fullmsg;
		return fullmsg.printf("%s in line:%ld column:%ld", msg, args.linenr, args.columnnr);
	}

	void
	JSON::parsewhitespace(Parserargs& args)
	{
		const char* str = args.json.c_str();
		for(;;) {
			char c = str[args.parserpos];
			switch (c) {
			case '\n':
				args.parserpos++;
				args.linenr++;
				args.columnnr = 1;
				break;
			case ' ':
			case '\r':
			case '\t':
				args.parserpos++;
				args.columnnr++;
				break;
			default:
				return;
			}
		}
	}

	// JSON number grammar (RFC 8259): -?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)?
	static bool
	json_number_valid(const char* p)
	{
		if (*p == '-') {
			p++;
		}
		if (*p == '0') {
			p++;
		} else if (*p >= '1' && *p <= '9') {
			while (*p >= '0' && *p <= '9') {
				p++;
			}
		} else {
			return false;
		}
		if (*p == '.') {
			p++;
			if (!(*p >= '0' && *p <= '9')) {
				return false;
			}
			while (*p >= '0' && *p <= '9') {
				p++;
			}
		}
		if (*p == 'e' || *p == 'E') {
			p++;
			if (*p == '+' || *p == '-') {
				p++;
			}
			if (!(*p >= '0' && *p <= '9')) {
				return false;
			}
			while (*p >= '0' && *p <= '9') {
				p++;
			}
		}
		return (*p == '\0');
	}

	// a valid JSON number as digits * 10^exp: digits without leading and
	// trailing zeros, empty for 0
	struct Decimal {
		bool neg = false;
		std::string digits;
		int64_t exp = 0;
	};

	static Decimal
	decimal(const char* p)
	{
		// larger exponents are limited to this, far more than any number
		// text in memory can need, and no overflow below
		const int64_t explimit = INT64_MAX / 4;
		Decimal ret;
		if (*p == '-') {
			ret.neg = true;
			p++;
		}
		int64_t fraclen = 0;
		bool frac = false;
		for (; (*p >= '0' && *p <= '9') || *p == '.'; p++) {
			if (*p == '.') {
				frac = true;
				continue;
			}
			if (!ret.digits.empty() || *p != '0') {
				ret.digits.push_back(*p);
			}
			if (frac) {
				fraclen++;
			}
		}
		int64_t e = 0;
		if (*p == 'e' || *p == 'E') {
			p++;
			bool eneg = (*p == '-');
			if (*p == '+' || *p == '-') {
				p++;
			}
			for (; *p >= '0' && *p <= '9'; p++) {
				e = (e <= (explimit - 9) / 10) ? e * 10 + (*p - '0') : explimit;
			}
			if (eneg) {
				e = -e;
			}
		}
		ret.exp = e - fraclen;
		size_t len = ret.digits.size();
		while (len > 0 && ret.digits[len - 1] == '0') {
			len--;
			ret.exp++;
		}
		ret.digits.resize(len);
		if (ret.digits.empty()) {
			// -0 is 0
			ret.neg = false;
			ret.exp = 0;
		}
		return ret;
	}

	// magnitude of the integral part, limited to max
	static uint64_t
	decimal_integral(const Decimal& d, uint64_t max)
	{
		int64_t intlen = (int64_t)d.digits.size() + d.exp;
		if (d.digits.empty() || intlen <= 0) {
			return 0;
		}
		if (intlen > 20) {
			return max;
		}
		uint64_t ret = 0;
		for (int64_t i = 0; i < intlen; i++) {
			unsigned digit = (i < (int64_t)d.digits.size()) ? d.digits[i] - '0' : 0;
			if (ret > (max - digit) / 10) {
				return max;
			}
			ret = ret * 10 + digit;
		}
		return ret;
	}

	static int
	decimal_compare(const Decimal& a, const Decimal& b)
	{
		int sa = a.digits.empty() ? 0 : (a.neg ? -1 : 1);
		int sb = b.digits.empty() ? 0 : (b.neg ? -1 : 1);
		if (sa != sb || sa == 0) {
			return (sa < sb) ? -1 : (sa > sb);
		}
		int ret = 0;
		// position of the first digit decides first, then the digits
		int64_t ma = (int64_t)a.digits.size() + a.exp;
		int64_t mb = (int64_t)b.digits.size() + b.exp;
		if (ma != mb) {
			ret = (ma < mb) ? -1 : 1;
		} else {
			size_t n = std::max(a.digits.size(), b.digits.size());
			for (size_t i = 0; i < n && ret == 0; i++) {
				char ca = (i < a.digits.size()) ? a.digits[i] : '0';
				char cb = (i < b.digits.size()) ? b.digits[i] : '0';
				ret = (ca < cb) ? -1 : (ca > cb);
			}
		}
		return sa * ret;
	}

	bool
	JSON::is_integer() const
	{
		if (!is_number()) {
			return false;
		}
		Decimal d = decimal(get_numstr().c_str());
		return d.exp >= 0;
	}

	int64_t
	JSON::get_int64() const
	{
		Decimal d = decimal(get_numstr().c_str());
		if (d.neg) {
			uint64_t mag = decimal_integral(d, (uint64_t)INT64_MAX + 1);
			return (mag == (uint64_t)INT64_MAX + 1) ? INT64_MIN : -(int64_t)mag;
		}
		return (int64_t)decimal_integral(d, INT64_MAX);
	}

	uint64_t
	JSON::get_uint64() const
	{
		Decimal d = decimal(get_numstr().c_str());
		if (d.neg) {
			return 0;
		}
		return decimal_integral(d, UINT64_MAX);
	}

	double
	JSON::get_double() const
	{
		const String& num = get_numstr();
		Decimal d = decimal(num.c_str());
		if (d.digits.empty()) {
			// -0 as strtod() gives it
			return (num[0] == '-') ? -0.0 : 0.0;
		}
		// without decimal point, so that the locale doesn't matter
		std::string txt;
		if (d.neg) {
			txt.push_back('-');
		}
		txt += d.digits;
		txt += 'e';
		txt += std::to_string(std::max<int64_t>(std::min<int64_t>(d.exp, 100000), -100000));
		return strtod(txt.c_str(), NULL);
	}

	int
	JSON::compare_number(const JSON& rh) const
	{
		return decimal_compare(decimal(get_numstr().c_str()), decimal(rh.get_numstr().c_str()));
	}

	int
	JSON::compare_number(const String& lh, const String& rh)
	{
		check_number(lh);
		check_number(rh);
		return decimal_compare(decimal(lh.c_str()), decimal(rh.c_str()));
	}

	void
	JSON::check_number(const String& num)
	{
		if (!json_number_valid(num.c_str())) {
			throw Error(S + "JSON: \"" + num + "\" is not a valid number");
		}
	}

	String
	JSON::parsestring(Parserargs& args, bool key)
	{
		const char* str = args.json.c_str();
		String ret;
		uint8_t c;

		while ((c = str[args.parserpos]) != '"') {
			if (c == '\0') {
				TError(parseerrormsg("unterminated string error", args));
			}
			switch (c) {
			case '\\':
				args.parserpos += 1;
				args.columnnr += 1;
				c = str[args.parserpos];
				switch(c) {
				case '\\':
				case '"':
				case '/':
					ret.push_back(c);
					args.parserpos += 1;
					args.columnnr += 1;
					break;
				case 'u':
					{
						args.parserpos += 1;
						uint32_t hval = 0;
						for (int i = 0; i < 4; i++) {
							hval <<= 4;
							c = str[args.parserpos];
							switch(c) {
							case 'a':
							case 'b':
							case 'c':
							case 'd':
							case 'e':
							case 'f':
								hval |= 10 + c - 'a';
								break;
							case 'A':
							case 'B':
							case 'C':
							case 'D':
							case 'E':
							case 'F':
								hval |= 10 + c - 'A';
								break;
							case '0':
							case '1':
							case '2':
							case '3':
							case '4':
							case '5':
							case '6':
							case '7':
							case '8':
							case '9':
								hval |= c - '0';
								break;
							default:
								TError(parseerrormsg("\\u encoding error", args));
							}
							args.parserpos += 1;
							args.columnnr += 1;
						}
						if ((hval & 0xfc00) == 0xd800) {
							if (str[args.parserpos] == '\0' || str[args.parserpos + 1] == '\0') {
								TError(parseerrormsg("\\u encoding error for low surrogate", args));
							}
							uint32_t lval = 0;
							// high surrogate, we need a continuation
							if ((str[args.parserpos] != '\\') || (str[args.parserpos + 1] != 'u')) {
								TError(parseerrormsg("high surrogate without following \\u encoding error", args));
							}
							args.parserpos += 2;
							for (int i = 0; i < 4; i++) {
								lval <<= 4;
								c = str[args.parserpos];
								switch(c) {
								case 'a':
								case 'b':
								case 'c':
								case 'd':
								case 'e':
								case 'f':
									lval |= 10 + c - 'a';
									break;
								case 'A':
								case 'B':
								case 'C':
								case 'D':
								case 'E':
								case 'F':
									lval |= 10 + c - 'A';
									break;
								case '0':
								case '1':
								case '2':
								case '3':
								case '4':
								case '5':
								case '6':
								case '7':
								case '8':
								case '9':
									lval |= c - '0';
									break;
								default:
									TError(parseerrormsg("\\u encoding error for low surrogate", args));
								}
								args.parserpos += 1;
								args.columnnr += 1;
							}
							if ((lval & 0xfc00) != 0xdc00) {
								TError(parseerrormsg("high surrogate without following low surrogate error", args));
							}
							hval = 0x10000 + (((hval & 0x3ff) << 10) | (lval & 0x3ff));
						} else if ((hval & 0xfc00) == 0xdc00) {
							// a low surrogate without high surrogate is no valid code point
							TError(parseerrormsg("low surrogate without high surrogate error", args));
						} else if (hval == 0) {
							// String is NUL terminated, an embedded NUL would cut the value
							TError(parseerrormsg("\\u0000 is not supported error", args));
						}
						ret.add_uint32(hval);
					}
					break;
				case 'b':
					ret.push_back(0x08);
					args.parserpos += 1;
					args.columnnr += 1;
					break;
				case 'f':
					ret.push_back(0x0c);
					args.parserpos += 1;
					args.columnnr += 1;
					break;
				case 'n':
					ret.push_back('\n');
					args.parserpos += 1;
					args.columnnr += 1;
					break;
				case 'r':
					ret.push_back('\r');
					args.parserpos += 1;
					args.columnnr += 1;
					break;
				case 't':
					ret.push_back('\t');
					args.parserpos += 1;
					args.columnnr += 1;
					break;
				default:
					TError(parseerrormsg("\\ encoding error", args));
				}
				break;
			default:
				if (key && c >= 0x80) {
					// generate() writes invalid UTF-8 as U+FFFD: a key keeps
					// it the same way, else keys that only differ in invalid
					// bytes would be written as the same key
					const char* p = &str[args.parserpos];
					size_t n = String::utf8_seq(p, str + args.json.length(), NULL);
					if (n == 1) {
						ret += "\xef\xbf\xbd";
					} else {
						ret.append(p, n);
					}
					args.parserpos += n;
					args.columnnr += n;
					break;
				}
				ret.push_back(c);
				args.parserpos += 1;
				args.columnnr += 1;
				break;
			}
		}
		args.parserpos += 1;
		args.columnnr += 1;
		return ret;
	}

	void
	JSON::iparse(Parserargs& args)
	{
		const char* jstr = args.json.c_str();
#ifndef WITH_VARIANT
		clear();
#endif

		if (args.depth == args.maxdepth) {
			TError(parseerrormsg((S + "json max parsedepth of " + args.maxdepth + " reached").c_str(), args));
		}
		++args.depth;

		parsewhitespace(args);
		if (args.json.compare(args.parserpos, 1, "\"") == 0) {
			args.parserpos += 1;
			args.columnnr += 1;
#ifdef WITH_VARIANT
			data.emplace<(int)Type::string>(parsestring(args));
#else
			type = Type::string;
			delete str;
			str = NULL;
			str = new String;
			*str = parsestring(args);
#endif
		} else if (args.json.compare(args.parserpos, 1, "[") == 0) {
			{
				bool cont = true;
#ifdef WITH_VARIANT
				data = Array<JSON>();
#else
				type = Type::array;
				delete array;
				array = NULL;
				array = new Array<JSON>;
#endif
				args.parserpos += 1;
				args.columnnr += 1;
				parsewhitespace(args);
				if (jstr[args.parserpos] == ']') {
					args.parserpos += 1;
					args.columnnr += 1;
					parsewhitespace(args);
					cont = false;
				}
				while (cont) {
#ifdef WITH_VARIANT
					auto* array = &std::get<Array<JSON>>(data);
#endif
					int64_t newpos = array->max + 1;
					(*array)[newpos].iparse(args);
					if (jstr[args.parserpos] != ',') {
						if (jstr[args.parserpos] != ']') {
							TError(parseerrormsg("no closing ']'", args));
						}
						args.parserpos += 1;
						args.columnnr += 1;
						cont = false;
					} else {
						args.parserpos += 1;
						args.columnnr += 1;
						parsewhitespace(args);
					}
				}
			}
		} else if (args.json.compare(args.parserpos, 1, "{") == 0) {
			{
				bool cont = true;
#ifdef WITH_VARIANT
				data = AArray<JSON>();
#else
				type = Type::object;
				delete aarray;
				aarray = NULL;
				aarray = new AArray<JSON>;
#endif
				args.parserpos += 1;
				args.columnnr += 1;
				parsewhitespace(args);
				if (jstr[args.parserpos] == '}') {
					args.parserpos += 1;
					args.columnnr += 1;
					parsewhitespace(args);
					cont = false;
				}
				while (cont) {
					if (jstr[args.parserpos] != '"') {
						TError(parseerrormsg("no key string", args));
					}
					args.parserpos += 1;
					args.columnnr += 1;
					String key = parsestring(args, true);
					parsewhitespace(args);
					if (jstr[args.parserpos] != ':') {
						TError(parseerrormsg("missing \":\"", args));
					}
					args.parserpos += 1;
					args.columnnr += 1;
					parsewhitespace(args);
#ifdef WITH_VARIANT
					auto* aarray = &std::get<AArray<JSON>>(data);
#endif
					(*aarray)[key].iparse(args);
					if (jstr[args.parserpos] != ',') {
						if (jstr[args.parserpos] != '}') {
							TError(parseerrormsg("no closing '}'", args));
						}
						args.parserpos += 1;
						args.columnnr += 1;
						cont = false;
					} else {
						args.parserpos += 1;
						args.columnnr += 1;
						parsewhitespace(args);
					}
				}
			}
		} else if (args.json.compare(args.parserpos, 4, "true") == 0) {
#ifdef WITH_VARIANT
			data = true;
#else
			type = Type::boolean;
			bool_state = true;
#endif
			args.parserpos += 4;
			args.columnnr += 4;
		} else if (args.json.compare(args.parserpos, 5, "false") == 0) {
#ifdef WITH_VARIANT
			data = false;
#else
			type = Type::boolean;
			bool_state = false;
#endif
			args.parserpos += 5;
			args.columnnr += 5;
		} else if (args.json.compare(args.parserpos, 4, "null") == 0) {
#ifdef WITH_VARIANT
			data = std::monostate();
#else
			type = Type::null;
#endif
			args.parserpos += 4;
			args.columnnr += 4;
		} else {
			{
				// probe for numberic data
#ifndef WITH_VARIANT
				type = Type::number;
#endif
				bool cont = true;
				String val;
				while (cont) {
					uint8_t c = jstr[args.parserpos];
					switch(c) {
					case '0':
					case '1':
					case '2':
					case '3':
					case '4':
					case '5':
					case '6':
					case '7':
					case '8':
					case '9':
					case '.':
					case '+':
					case '-':
					case 'E':
					case 'e':
						if (c == '.' && val == "") { // floats must start with '0'
							TError(parseerrormsg("Not a number", args));
						} else if ((val == "0" || val == "-0" || val == "+0") && !(c == '.' || c == 'e' || c == 'E')) { // numbers must not have leading zeros
							TError(parseerrormsg("Not a number", args));
						}
						val.push_back(c);
						args.parserpos += 1;
						args.columnnr += 1;
						break;
					default:
						cont = false;
					}
				}
				if (val.length() == 0) {
					// neither a number nor any other known token
					TError(parseerrormsg("Unexpected character", args));
				}
				// strtod() also accepts "+1", "1." and ".5", JSON does not
				if (!json_number_valid(val.c_str())) {
				    TError(parseerrormsg("Not a number", args));
				}
#ifdef WITH_VARIANT
				data.emplace<(int)Type::number>(val);
#else
				delete str;
				str = NULL;
				str = new String;
				*str = val;
#endif
			}
		}
		--args.depth;
		parsewhitespace(args);
	}

	void
	JSON::create_table(AArray<JSON>& val, const String& path) const
	{
#ifdef WITH_VARIANT
		switch((Type)data.index()) {
#else
		switch(type) {
#endif
		case Type::null:
		case Type::string:
		case Type::number:
		case Type::boolean:
			val[path] = *this;
			break;
		case Type::object:
			{
#ifdef WITH_VARIANT
				auto* aarray = &std::get<AArray<JSON>>(data);
#endif
				Array<String> keys = aarray->getkeys(true);
				for (const auto& key : keys) {
					String subpath = path + "[\"" + key + "\"]";
					(*aarray)[key].create_table(val, subpath);
				}
			}
			break;
		case Type::array:
#ifdef WITH_VARIANT
			auto* array = &std::get<Array<JSON>>(data);
#endif
			for (int i = 0; i <= array->max; i++) {
				String subpath = path + "[" + i + "]";
				if (array->exists(i)) {
					(*array)[i].create_table(val, subpath);
				} else {
					// a NULL slot is handled like null
					val[subpath] = JSON();
				}
			}
			break;
		}
	}

#ifndef WITH_VARIANT
	void
	JSON::clear()
	{
		type = Type::null;
		delete str;
		str = NULL;
		delete array;
		array = NULL;
		delete aarray;
		aarray = NULL;
	}
#endif

	String
	JSON::ESC(const String& val)
	{
		String ret;
		const uint8_t* p = (const uint8_t*)val.c_str();
		const size_t len = val.length();
		for (size_t i = 0; i < len;) {
			uint8_t tmp = p[i];

			if (tmp >= 0x80) {
				// JSON text must be UTF-8: copy valid sequences, replace
				// anything else (stray continuation bytes, truncated or
				// overlong sequences, surrogates, > U+10FFFF) by U+FFFD
				size_t seqlen = 0;
				uint32_t cp = 0;
				uint32_t mincp = 0;
				if ((tmp & 0xe0) == 0xc0) {
					seqlen = 2;
					cp = tmp & 0x1f;
					mincp = 0x80;
				} else if ((tmp & 0xf0) == 0xe0) {
					seqlen = 3;
					cp = tmp & 0x0f;
					mincp = 0x800;
				} else if ((tmp & 0xf8) == 0xf0) {
					seqlen = 4;
					cp = tmp & 0x07;
					mincp = 0x10000;
				}
				bool valid = (seqlen != 0 && i + seqlen <= len);
				for (size_t k = 1; valid && k < seqlen; k++) {
					if ((p[i + k] & 0xc0) != 0x80) {
						valid = false;
					} else {
						cp = (cp << 6) | (p[i + k] & 0x3f);
					}
				}
				if (valid && (cp < mincp || cp > 0x10ffff ||
				    (cp >= 0xd800 && cp <= 0xdfff))) {
					valid = false;
				}
				if (valid) {
					ret.append((const char*)&p[i], seqlen);
					i += seqlen;
				} else {
					ret += "\xef\xbf\xbd";
					i++;
				}
				continue;
			}
			i++;

			switch (tmp) {
			case '\\':
				ret += "\\\\";
				break;
			case '"':
				ret += "\\\"";
				break;
			case '/':
				ret += "\\/";
				break;
			case '\b':
				ret += "\\b";
				break;
			case '\t':
				ret += "\\t";
				break;
			case '\n':
				ret += "\\n";
				break;
			case '\f':
				ret += "\\f";
				break;
			case '\r':
				ret += "\\r";
				break;
			default:
				if (tmp < 0x20) {
					uint8_t nibble;
					ret += "\\u00";
					nibble = tmp >> 4;
					ret.push_back(bintonibble(nibble));
					nibble = tmp & 0xf;
					ret.push_back(bintonibble(nibble));
				} else {
					ret.push_back(tmp);
				}
			}
		}
		return ret;
	}

	String
	JSON::generate(bool formated) const
	{
		String ret;
		int_generate(ret, formated, 0);
		if (formated) {
			ret += S + "\n";
		}
		return ret;
	}

	void
	JSON::int_generate(String& val, bool formated, int level) const
	{
		String indent;
		String indentx;
		if (formated) {
			for (int i = 0; i < level; ++i) {
				indent.push_back('\t');
			}
			indentx = indent;
			indentx.push_back('\t');
		}
#ifdef WITH_VARIANT
		switch((Type)data.index()) {
#else
		switch(type) {
#endif
		case Type::null:
			val += S + "null";
			break;
		case Type::string:
#ifdef WITH_VARIANT
			val += S + "\"" + ESC(std::get<(int)Type::string>(data)) + "\"";
#else
			val += S + "\"" + ESC(*str) + "\"";
#endif
			break;
		case Type::object:
			{
#ifdef WITH_VARIANT
				auto* aarray = &std::get<AArray<JSON>>(data);
#endif

				if (formated) {
					auto pairs = aarray->getpairs(true);
					val += S + "{\n";
					for (int i = 0; i <= pairs.max; i++) {
						val += indentx + "\"" + ESC(*pairs[i].first) + "\" : ";
						pairs[i].second->int_generate(val, formated, level + 1);
						if (i != pairs.max) {
							val += S + ",\n";
						} else {
							val += "\n";
						}
					}
					val += indent + "}";
				} else {
					val += S + "{";
					for (auto it = aarray->begin(); it != aarray->end(); ++it) {
						val += S + "\"" + ESC(it->first) + "\":";
						it->second.int_generate(val, formated, level + 1);
						auto tmp_it = it;
						++tmp_it;
						if (tmp_it != aarray->end()) {
							val += S + ",";
						}
					}
					val += "}";
				}
			}
			break;
		case Type::number:
#ifdef WITH_VARIANT
			val += std::get<(int)Type::number>(data);
#else
			val += *str;
#endif
			break;
		case Type::array:
			{
#ifdef WITH_VARIANT
				auto* array = &std::get<Array<JSON>>(data);
#endif
				if (formated) {
					val += S + "[\n";
				} else {
					val += S + "[";
				}
				for (int i = 0; i <= array->max; i++) {
					if (formated) {
						val += indentx;
					}
					// a NULL slot (see Array::exists()) is written as null
					if (array->exists(i)) {
						(*array)[i].int_generate(val, formated, level + 1);
					} else {
						val += "null";
					}
					if (i != array->max) {
						if (formated) {
							val += S + ",\n";
						} else {
							val += S + ",";
						}
					} else if (formated) {
						val += "\n";
					}
				}
				if (formated) {
					val += indent + "]";
				} else {
					val += "]";
				}
			}
			break;
		case Type::boolean:
#ifdef WITH_VARIANT
			val += (std::get<bool>(data)) ? "true" : "false";
#else
			val += S + ((bool_state) ? "true" : "false");
#endif
			break;
		}
	}

	JSON&
	JSON::operator=(const JSON& rh)
	{
#ifdef WITH_VARIANT
		// rh may live inside our own tree (j = j["a"], j = std::move(j["a"].get_array())),
		// so build the new value first: assigning to data destroys the old tree
		// (std::variant copies a bool directly into the destroyed storage)
		auto tmp = rh.data;
		data = std::move(tmp);
#else
		clear();
		type = rh.type;
		switch(type) {
		case Type::string:
			str = new String;
			*str = *rh.str;
			break;
		case Type::number:
			str = new String;
			*str = *rh.str;
			break;
		case Type::boolean:
			bool_state = rh.bool_state;
			break;
		case Type::array:
			array = new Array<JSON>;
			*array = *rh.array;
			break;
		case Type::object:
			aarray = new AArray<JSON>;
			*aarray = *rh.aarray;
			break;
		case Type::null:
			break;
		}
#endif
		return *this;
	}

	JSON&
	JSON::operator=(JSON&& rh) noexcept
	{
#ifdef WITH_VARIANT
		// rh may live inside our own tree (j = j["a"], j = std::move(j["a"].get_array())),
		// so build the new value first: assigning to data destroys the old tree
		auto tmp = std::move(rh.data);
		data = std::move(tmp);
#else
		clear();
		type = rh.type;
		switch(type) {
		case Type::string:
		case Type::number:
			std::swap(str, rh.str);
			break;
		case Type::boolean:
			bool_state = rh.bool_state;
			break;
		case Type::array:
			std::swap(array, rh.array);
			break;
		case Type::object:
			std::swap(aarray, rh.aarray);
			break;
		case Type::null:
			break;
		}
#endif
		return *this;
	}

	JSON&
	JSON::operator=(bool rh) noexcept
	{
#ifdef WITH_VARIANT
		data = rh;
#else
		clear();
		type = Type::boolean;
		bool_state = rh;
#endif
		return *this;
	}

	JSON&
	JSON::operator=(const char* rh)
	{
#ifdef WITH_VARIANT
		// rh may live inside our own tree (j = j["a"], j = std::move(j["a"].get_array())),
		// so build the new value first: assigning to data destroys the old tree
		String tmp(rh);
		data.emplace<(int)Type::string>(std::move(tmp));
#else
		clear();
		type = Type::string;
		str = new String;
		*str = rh;
#endif
		return *this;
	}

	JSON&
	JSON::operator=(const String& rh)
	{
#ifdef WITH_VARIANT
		// rh may live inside our own tree (j = j["a"], j = std::move(j["a"].get_array())),
		// so build the new value first: assigning to data destroys the old tree
		String tmp(rh);
		data.emplace<(int)Type::string>(std::move(tmp));
#else
		clear();
		type = Type::string;
		str = new String;
		*str = rh;
#endif
		return *this;
	}

	JSON&
	JSON::operator=(String&& rh) noexcept
	{
#ifdef WITH_VARIANT
		String tmp(std::move(rh));
		data.emplace<(int)Type::string>(std::move(tmp));
#else
		clear();
		type = Type::string;
		str = new String;
		*str = std::move(rh);
#endif
		return *this;
	}

	JSON&
	JSON::operator=(int64_t rh)
	{
#ifdef WITH_VARIANT
		data.emplace<(int)Type::number>(rh);
#else
		clear();
		type = Type::number;
		str = new String;
		*str = String(rh);
#endif
		return *this;
	}

	JSON&
	JSON::operator=(const Array<JSON>& rh)
	{
#ifdef WITH_VARIANT
		Array<JSON> tmp(rh);
		data.emplace<(int)Type::array>(std::move(tmp));
#else
		clear();
		type = Type::array;
		array = new Array<JSON>;
		*array = rh;
#endif
		return *this;
	}

	JSON&
	JSON::operator=(Array<JSON>&& rh) noexcept
	{
#ifdef WITH_VARIANT
		Array<JSON> tmp(std::move(rh));
		data.emplace<(int)Type::array>(std::move(tmp));
#else
		clear();
		type = Type::array;
		array = new Array<JSON>;
		*array = std::move(rh);
#endif
		return *this;
	}

	JSON&
	JSON::operator=(const AArray<JSON>& rh)
	{
#ifdef WITH_VARIANT
		AArray<JSON> tmp(rh);
		data.emplace<(int)Type::object>(std::move(tmp));
#else
		clear();
		type = Type::object;
		aarray = new AArray<JSON>;
		*aarray = rh;
#endif
		return *this;
	}

	JSON&
	JSON::operator=(AArray<JSON>&& rh) noexcept
	{
#ifdef WITH_VARIANT
		AArray<JSON> tmp(std::move(rh));
		data.emplace<(int)Type::object>(std::move(tmp));
#else
		clear();
		type = Type::object;
		aarray = new AArray<JSON>;
		*aarray = std::move(rh);
#endif
		return *this;
	}

	const JSON&
	JSON::set_null() noexcept
	{
#ifdef WITH_VARIANT
			data = std::monostate();
#else
		clear();
		type = Type::null;
#endif
		return *this;
	}

	bool
	JSON::operator==(const char* rh) const
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::string, rh);
		return std::get<(int)Type::string>(data) == rh;
#else
		cassertm(type == Type::string, rh);
		return *str == rh;
#endif
	}

	bool
	JSON::operator==(const String& rh) const
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::string, rh.c_str());
		return std::get<(int)Type::string>(data) == rh;
#else
		cassertm(type == Type::string, rh.c_str());
		return *str == rh;
#endif
	}

	bool
	JSON::operator!=(const char* rh) const
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::string, rh);
		return std::get<(int)Type::string>(data) != rh;
#else
		cassertm(type == Type::string, rh);
		return *str != rh;
#endif
	}

	bool
	JSON::operator!=(const String& rh) const
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::string, rh.c_str());
		return std::get<(int)Type::string>(data) != rh;
#else
		cassertm(type == Type::string, rh.c_str());
		return *str != rh;
#endif
	}

	const JSON&
	JSON::operator[](const char* rh) const
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::object, rh);
		return std::get<(int)Type::object>(data)[rh];
#else
		cassertm(type == Type::object, rh);
		JSON* ret;
		ret = &(*aarray)[rh];
		return *ret;
#endif
	}

	JSON&
	JSON::operator[](const char* rh)
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::object, rh);
		return std::get<(int)Type::object>(data)[rh];
#else
		cassertm(type == Type::object, rh);
		JSON* ret;
		ret = &(*aarray)[rh];
		return *ret;
#endif
	}

	const JSON&
	JSON::operator[](const String& rh) const
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::object, rh.c_str());
		return std::get<(int)Type::object>(data)[rh];
#else
		cassertm(type == Type::object, rh.c_str());
		JSON* ret;
		ret = &(*aarray)[rh];
		return *ret;
#endif
	}

	JSON&
	JSON::operator[](const String& rh)
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::object, rh.c_str());
		return std::get<(int)Type::object>(data)[rh];
#else
		cassertm(type == Type::object, rh.c_str());
		JSON* ret;
		ret = &(*aarray)[rh];
		return *ret;
#endif
	}

	const JSON&
	JSON::operator[](int64_t rh) const
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::array, (S + rh).c_str());
		return std::get<(int)Type::array>(data)[rh];
#else
		cassertm(type == Type::array, (S + rh).c_str());
		JSON* ret;
		ret = &(*array)[rh];
		return *ret;
#endif
	}

	JSON&
	JSON::operator[](int64_t rh)
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::array, (S + rh).c_str());
		return std::get<(int)Type::array>(data)[rh];
#else
		cassertm(type == Type::array, (S + rh).c_str());
		JSON* ret;
		ret = &(*array)[rh];
		return *ret;
#endif
	}

	JSON::operator bool() const
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::boolean, (S + data.index()).c_str());
		return std::get<bool>(data);
#else
		cassertm(type == Type::boolean, (S + (int)type).c_str());
		return bool_state;
#endif
	}

	const String&
	JSON::get_numstr() const
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::number, (S + data.index()).c_str());
		return std::get<(int)Type::number>(data);
#else
		cassertm(type == Type::number, (S + (int)type).c_str());
		return *str;
#endif
	}
	const String&
	JSON::get_str() const
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::string, (S + data.index()).c_str());
		return std::get<(int)Type::string>(data);
#else
		cassertm(type == Type::string, (S + (int)type).c_str());
		return *str;
#endif
	}

	const char*
	JSON::c_str() const
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::string, (S + data.index()).c_str());
		return std::get<(int)Type::string>(data).c_str();
#else
		cassertm(type == Type::string, (S + (int)type).c_str());
		return str->c_str();
#endif
	}

	Array<JSON>&
	JSON::get_array()
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::array, (S + data.index()).c_str());
		return const_cast<Array<JSON>&>(std::get<(int)Type::array>(data));
#else
		cassertm(type == Type::array, (S + (int)type).c_str());
		return *array;
#endif
	}

	int64_t
	JSON::get_max() const
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::array, (S + data.index()).c_str());
		return std::get<(int)Type::array>(data).max;
#else
		cassertm(type == Type::array, (S + (int)type).c_str());
		return array->max;
#endif
	}

	AArray<JSON>&
	JSON::get_object()
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::object, (S + data.index()).c_str());
		return (std::get<(int)Type::object>(data));
#else
		cassertm(type == Type::object, (S + (int)type).c_str());
		return *aarray;
#endif
	}

	bool
	JSON::exists(const String& rh) const
	{
		return contains(rh);
	}

	bool
	JSON::contains(const String& rh) const
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::object, (S + data.index()).c_str());
		return std::get<(int)Type::object>(data).contains(rh);
#else
		cassertm(type == Type::object, rh.c_str());
		return aarray->contains(rh);
#endif
	}

	const Array<JSON>&
	JSON::get_array() const
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::array, (S + data.index()).c_str());
		return std::get<(int)Type::array>(data);
#else
		cassertm(type == Type::array, (S + (int)type).c_str());
		return *array;
#endif
	}

	const AArray<JSON>&
	JSON::get_object() const
	{
#ifdef WITH_VARIANT
		cassertm(data.index() == (int)Type::object, (S + data.index()).c_str());
		return std::get<(int)Type::object>(data);
#else
		cassertm(type == Type::object, (S + (int)type).c_str());
		return *aarray;
#endif
	}

	bool
	JSON::is_null() const noexcept
	{
#ifdef WITH_VARIANT
		auto type = (Type)data.index();
#endif
		return (type == Type::null);
	}

	bool
	JSON::is_string() const noexcept
	{
#ifdef WITH_VARIANT
		auto type = (Type)data.index();
#endif
		return (type == Type::string);
	}

	bool
	JSON::is_object() const noexcept
	{
#ifdef WITH_VARIANT
		auto type = (Type)data.index();
#endif
		return (type == Type::object);
	}

	bool
	JSON::is_number() const noexcept
	{
#ifdef WITH_VARIANT
		auto type = (Type)data.index();
#endif
		return (type == Type::number);
	}

	bool
	JSON::is_array() const noexcept
	{
#ifdef WITH_VARIANT
		auto type = (Type)data.index();
#endif
		return (type == Type::array);
	}

	bool
	JSON::is_boolean() const noexcept
	{
#ifdef WITH_VARIANT
		auto type = (Type)data.index();
#endif
		return (type == Type::boolean);
	}

	bool
	JSON::is_type(const String& t) const noexcept
	{
		bool ret = false;
#ifdef WITH_VARIANT
		auto type = (Type)data.index();
#endif

		if (t == "string" && type == Type::string) {
			ret = true;
		} else if (t == "number" && type == Type::number) {
			ret = true;
		} else if (t == "boolean" && type == Type::boolean) {
			ret = true;
		} else if (t == "array" && type == Type::array) {
			ret = true;
		} else if (t == "aarray" && type == Type::object) {
			ret = true;
		}

		return ret;
	}

	JSON::Type
	JSON::get_type() const noexcept
	{
#ifdef WITH_VARIANT
		int type = data.index();
#endif
		return (Type)type;
	}

	String
	JSON::tinfo() const
	{
		String ret;
		ret << "(" << typeid(*this).name() << "@" << this << ")";
		return ret;
	}


	// JSON Pointer (RFC 6901) and JSONPath (RFC 9535) without filters

	namespace {
		// NULL slots of an array are null values, const access can't create them
		const JSON&
		null_json()
		{
			static const JSON null;
			return null;
		}

		const JSON*
		elem(const JSON* node, int64_t i)
		{
			const Array<JSON>& a = node->get_array();
			if (i < 0 || i > a.max) {
				return nullptr;
			}
			return a.exists(i) ? &a[i] : &null_json();
		}

		JSON*
		elem(JSON* node, int64_t i)
		{
			Array<JSON>& a = node->get_array();
			if (i < 0 || i > a.max) {
				return nullptr;
			}
			// creates the null value of a NULL slot
			return &a[i];
		}

		const JSON*
		member(const JSON* node, const String& key)
		{
			const AArray<JSON>& o = node->get_object();
			return o.contains(key) ? &o[key] : nullptr;
		}

		JSON*
		member(JSON* node, const String& key)
		{
			AArray<JSON>& o = node->get_object();
			return o.contains(key) ? &o[key] : nullptr;
		}

		// RFC 6901 array index: "0" or digits without leading zero, -1 if not
		int64_t
		pointer_index(const String& token)
		{
			if (token.empty() || token.length() > 10 || (token[0] == '0' && token.length() > 1)) {
				return -1;
			}
			int64_t ret = 0;
			for (char c : token) {
				if (c < '0' || c > '9') {
					return -1;
				}
				ret = ret * 10 + (c - '0');
			}
			return (ret <= INT_MAX) ? ret : -1;
		}

		std::vector<String>
		pointer_tokens(const String& ptr)
		{
			std::vector<String> ret;
			if (ptr.empty()) {
				return ret;
			}
			if (ptr[0] != '/') {
				throw JSON::Error(S + "JSON pointer \"" + ptr + "\" must be empty or start with /");
			}
			String token;
			for (size_t i = 1; i <= ptr.length(); i++) {
				if (i == ptr.length() || ptr[i] == '/') {
					ret.push_back(std::move(token));
					token.clear();
				} else if (ptr[i] == '~') {
					if (i + 1 < ptr.length() && (ptr[i + 1] == '0' || ptr[i + 1] == '1')) {
						token.push_back(ptr[i + 1] == '0' ? '~' : '/');
						i++;
					} else {
						throw JSON::Error(S + "JSON pointer \"" + ptr + "\": ~ must be followed by 0 or 1");
					}
				} else {
					token.push_back(ptr[i]);
				}
			}
			return ret;
		}

		template <class J>
		J*
		pointer_find(J* node, const String& ptr)
		{
			for (const auto& token : pointer_tokens(ptr)) {
				if (node->is_object()) {
					node = member(node, token);
				} else if (node->is_array()) {
					int64_t i = pointer_index(token);
					node = (i >= 0) ? elem(node, i) : nullptr;
				} else {
					node = nullptr;
				}
				if (node == nullptr) {
					break;
				}
			}
			return node;
		}

		// JSONPath

		struct PathSelector {
			enum class Kind { name, wildcard, index, slice };
			explicit PathSelector(Kind nkind = Kind::name) : kind(nkind) {
			}
			Kind kind;
			String name;
			int64_t index = 0;
			bool has_start = false;
			bool has_end = false;
			bool has_step = false;
			int64_t start = 0;
			int64_t end = 0;
			int64_t step = 1;
		};

		struct PathSegment {
			bool descendant = false;
			std::vector<PathSelector> selectors;
		};

		class PathParser {
		public:
			PathParser(const String& npath) : path(npath) {
			}
			std::vector<PathSegment> parse();
		private:
			const String& path;
			size_t pos = 0;

			[[noreturn]] void fail(const char* msg) const {
				throw JSON::Error(S + "JSONPath \"" + path + "\": " + msg + " at position " + (int64_t)pos);
			}
			int peek(size_t off = 0) const {
				return (pos + off < path.length()) ? (uint8_t)path[pos + off] : -1;
			}
			static bool is_blank(int c) {
				return c == ' ' || c == '\t' || c == '\n' || c == '\r';
			}
			void skip_blank() {
				while (is_blank(peek())) {
					pos++;
				}
			}
			static bool name_first(int c) {
				return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 0x80;
			}
			String shorthand_name();
			String string_literal();
			uint32_t hex4();
			bool int_literal(int64_t& val);
			PathSelector selector();
			void bracketed(PathSegment& seg);
		};

		String
		PathParser::shorthand_name()
		{
			if (!name_first(peek())) {
				fail("member name expected");
			}
			size_t first = pos;
			while (name_first(peek()) || (peek() >= '0' && peek() <= '9')) {
				pos++;
			}
			return path.substr(first, pos - first);
		}

		uint32_t
		PathParser::hex4()
		{
			uint32_t ret = 0;
			for (int i = 0; i < 4; i++) {
				int c = peek();
				ret <<= 4;
				if (c >= '0' && c <= '9') {
					ret |= c - '0';
				} else if (c >= 'a' && c <= 'f') {
					ret |= c - 'a' + 10;
				} else if (c >= 'A' && c <= 'F') {
					ret |= c - 'A' + 10;
				} else {
					fail("4 hex digits expected after \\u");
				}
				pos++;
			}
			return ret;
		}

		String
		PathParser::string_literal()
		{
			int quote = peek();
			pos++;
			String ret;
			for (;;) {
				int c = peek();
				if (c < 0) {
					fail("unterminated string");
				}
				if (c == quote) {
					pos++;
					return ret;
				}
				if (c < 0x20) {
					fail("control character in string");
				}
				if (c != '\\') {
					ret.push_back((char)c);
					pos++;
					continue;
				}
				pos++;
				c = peek();
				pos++;
				switch (c) {
				case 'b': ret.push_back('\b'); break;
				case 'f': ret.push_back('\f'); break;
				case 'n': ret.push_back('\n'); break;
				case 'r': ret.push_back('\r'); break;
				case 't': ret.push_back('\t'); break;
				case '/': ret.push_back('/'); break;
				case '\\': ret.push_back('\\'); break;
				case 'u': {
						uint32_t cp = hex4();
						if (cp >= 0xdc00 && cp <= 0xdfff) {
							fail("unpaired low surrogate");
						}
						if (cp >= 0xd800 && cp <= 0xdbff) {
							if (peek() != '\\' || peek(1) != 'u') {
								fail("high surrogate without low surrogate");
							}
							pos += 2;
							uint32_t lo = hex4();
							if (lo < 0xdc00 || lo > 0xdfff) {
								fail("high surrogate without low surrogate");
							}
							cp = 0x10000 + ((cp - 0xd800) << 10) + (lo - 0xdc00);
						}
						// UTF-8
						if (cp < 0x80) {
							ret.push_back((char)cp);
						} else if (cp < 0x800) {
							ret.push_back((char)(0xc0 | (cp >> 6)));
							ret.push_back((char)(0x80 | (cp & 0x3f)));
						} else if (cp < 0x10000) {
							ret.push_back((char)(0xe0 | (cp >> 12)));
							ret.push_back((char)(0x80 | ((cp >> 6) & 0x3f)));
							ret.push_back((char)(0x80 | (cp & 0x3f)));
						} else {
							ret.push_back((char)(0xf0 | (cp >> 18)));
							ret.push_back((char)(0x80 | ((cp >> 12) & 0x3f)));
							ret.push_back((char)(0x80 | ((cp >> 6) & 0x3f)));
							ret.push_back((char)(0x80 | (cp & 0x3f)));
						}
					}
					break;
				default:
					if (c == quote) {
						ret.push_back((char)c);
					} else {
						pos--;
						fail("invalid escape sequence");
					}
				}
			}
		}

		// -?(0|[1-9][0-9]*) within +-(2^53-1), "-0" is not allowed
		bool
		PathParser::int_literal(int64_t& val)
		{
			size_t first = pos;
			bool neg = false;
			if (peek() == '-') {
				neg = true;
				pos++;
			}
			if (peek() == '0') {
				pos++;
				if (neg) {
					fail("-0 is not allowed");
				}
				if (peek() >= '0' && peek() <= '9') {
					fail("leading zero");
				}
				val = 0;
				return true;
			}
			if (!(peek() >= '1' && peek() <= '9')) {
				pos = first;
				return false;
			}
			const int64_t limit = ((int64_t)1 << 53) - 1;
			int64_t v = 0;
			while (peek() >= '0' && peek() <= '9') {
				v = v * 10 + (peek() - '0');
				if (v > limit) {
					fail("integer out of range");
				}
				pos++;
			}
			val = neg ? -v : v;
			return true;
		}

		PathSelector
		PathParser::selector()
		{
			PathSelector sel;
			int c = peek();
			if (c == '\'' || c == '"') {
				sel.kind = PathSelector::Kind::name;
				sel.name = string_literal();
				return sel;
			}
			if (c == '*') {
				pos++;
				sel.kind = PathSelector::Kind::wildcard;
				return sel;
			}
			if (c == '?') {
				fail("filter expressions are not supported");
			}
			// index or slice [start S] ":" S [end S] [":" [S step]]
			int64_t val;
			bool have = int_literal(val);
			skip_blank();
			if (peek() != ':') {
				if (!have) {
					fail("selector expected");
				}
				sel.kind = PathSelector::Kind::index;
				sel.index = val;
				return sel;
			}
			sel.kind = PathSelector::Kind::slice;
			if (have) {
				sel.has_start = true;
				sel.start = val;
			}
			pos++;
			skip_blank();
			if (int_literal(val)) {
				sel.has_end = true;
				sel.end = val;
				skip_blank();
			}
			if (peek() == ':') {
				pos++;
				skip_blank();
				if (int_literal(val)) {
					sel.has_step = true;
					sel.step = val;
				}
			}
			return sel;
		}

		void
		PathParser::bracketed(PathSegment& seg)
		{
			// at '['
			pos++;
			for (;;) {
				skip_blank();
				seg.selectors.push_back(selector());
				skip_blank();
				if (peek() == ',') {
					pos++;
					continue;
				}
				if (peek() != ']') {
					fail("',' or ']' expected");
				}
				pos++;
				return;
			}
		}

		std::vector<PathSegment>
		PathParser::parse()
		{
			std::vector<PathSegment> ret;
			if (peek() != '$') {
				fail("must start with $");
			}
			pos++;
			for (;;) {
				size_t before = pos;
				skip_blank();
				if (peek() < 0) {
					if (pos != before) {
						fail("blank at the end");
					}
					return ret;
				}
				PathSegment seg;
				if (peek() == '.' && peek(1) == '.') {
					pos += 2;
					seg.descendant = true;
					if (peek() == '[') {
						bracketed(seg);
					} else if (peek() == '*') {
						pos++;
						seg.selectors.push_back(PathSelector{PathSelector::Kind::wildcard});
					} else {
						PathSelector sel{PathSelector::Kind::name};
						sel.name = shorthand_name();
						seg.selectors.push_back(std::move(sel));
					}
				} else if (peek() == '.') {
					pos++;
					if (peek() == '*') {
						pos++;
						seg.selectors.push_back(PathSelector{PathSelector::Kind::wildcard});
					} else {
						PathSelector sel{PathSelector::Kind::name};
						sel.name = shorthand_name();
						seg.selectors.push_back(std::move(sel));
					}
				} else if (peek() == '[') {
					bracketed(seg);
				} else {
					fail("'.', '..' or '[' expected");
				}
				ret.push_back(std::move(seg));
			}
		}

		// normalized path element (RFC 9535 2.7)
		String
		path_name(const String& name)
		{
			String ret = "['";
			for (char ch : name) {
				uint8_t c = ch;
				switch (c) {
				case '\b': ret += "\\b"; break;
				case '\f': ret += "\\f"; break;
				case '\n': ret += "\\n"; break;
				case '\r': ret += "\\r"; break;
				case '\t': ret += "\\t"; break;
				case '\'': ret += "\\'"; break;
				case '\\': ret += "\\\\"; break;
				default:
					if (c < 0x20) {
						char buf[8];
						snprintf(buf, sizeof(buf), "\\u%04x", c);
						ret += buf;
					} else {
						ret.push_back(ch);
					}
				}
			}
			ret += "']";
			return ret;
		}

		template <class J>
		struct PathNode {
			J* node;
			String path;
		};

		template <class J>
		void
		apply_selector(const PathSelector& sel, const PathNode<J>& in, bool with_path, std::vector<PathNode<J>>& out)
		{
			J* node = in.node;
			auto add_member = [&](const String& key) {
				J* m = member(node, key);
				if (m != nullptr) {
					out.push_back(PathNode<J>{m, with_path ? in.path + path_name(key) : String()});
				}
			};
			auto add_elem = [&](int64_t i) {
				J* e = elem(node, i);
				if (e != nullptr) {
					out.push_back(PathNode<J>{e, with_path ? in.path + "[" + i + "]" : String()});
				}
			};
			switch (sel.kind) {
			case PathSelector::Kind::name:
				if (node->is_object()) {
					add_member(sel.name);
				}
				break;
			case PathSelector::Kind::wildcard:
				if (node->is_object()) {
					// member order is not defined, sorted for stable results
					for (const auto& key : node->get_object().getkeys(true)) {
						add_member(key);
					}
				} else if (node->is_array()) {
					int64_t len = node->get_max() + 1;
					for (int64_t i = 0; i < len; i++) {
						add_elem(i);
					}
				}
				break;
			case PathSelector::Kind::index:
				if (node->is_array()) {
					int64_t len = node->get_max() + 1;
					int64_t i = (sel.index < 0) ? len + sel.index : sel.index;
					if (i >= 0 && i < len) {
						add_elem(i);
					}
				}
				break;
			case PathSelector::Kind::slice:
				if (node->is_array()) {
					// RFC 9535 2.3.4.2.2
					int64_t len = node->get_max() + 1;
					int64_t step = sel.has_step ? sel.step : 1;
					if (step == 0) {
						break;
					}
					int64_t start = sel.has_start ? sel.start : (step > 0 ? 0 : len - 1);
					int64_t end = sel.has_end ? sel.end : (step > 0 ? len : -len - 1);
					auto normalize = [len](int64_t i) { return (i >= 0) ? i : len + i; };
					start = normalize(start);
					end = normalize(end);
					if (step > 0) {
						int64_t lower = std::min(std::max<int64_t>(start, 0), len);
						int64_t upper = std::min(std::max<int64_t>(end, 0), len);
						for (int64_t i = lower; i < upper; i += step) {
							add_elem(i);
						}
					} else {
						int64_t upper = std::min(std::max<int64_t>(start, -1), len - 1);
						int64_t lower = std::min(std::max<int64_t>(end, -1), len - 1);
						for (int64_t i = upper; lower < i; i += step) {
							add_elem(i);
						}
					}
				}
				break;
			}
		}

		// the node and all its descendants, the node first, then the
		// children in order, each followed by its descendants
		template <class J>
		void
		descendants(PathNode<J> in, bool with_path, std::vector<PathNode<J>>& out)
		{
			std::vector<PathNode<J>> children;
			apply_selector(PathSelector{PathSelector::Kind::wildcard}, in, with_path, children);
			out.push_back(std::move(in));
			for (auto& child : children) {
				descendants(std::move(child), with_path, out);
			}
		}

		template <class J>
		std::vector<J*>
		path_query(J* root, const String& path, std::vector<String>* paths)
		{
			std::vector<PathSegment> segments = PathParser(path).parse();
			bool with_path = (paths != nullptr);
			std::vector<PathNode<J>> nodes;
			nodes.push_back(PathNode<J>{root, with_path ? String("$") : String()});
			for (const auto& seg : segments) {
				std::vector<PathNode<J>> next;
				for (const auto& n : nodes) {
					if (seg.descendant) {
						std::vector<PathNode<J>> all;
						descendants(n, with_path, all);
						for (const auto& d : all) {
							for (const auto& sel : seg.selectors) {
								apply_selector(sel, d, with_path, next);
							}
						}
					} else {
						for (const auto& sel : seg.selectors) {
							apply_selector(sel, n, with_path, next);
						}
					}
				}
				nodes = std::move(next);
			}
			std::vector<J*> ret;
			ret.reserve(nodes.size());
			if (paths != nullptr) {
				paths->clear();
				paths->reserve(nodes.size());
			}
			for (auto& n : nodes) {
				ret.push_back(n.node);
				if (paths != nullptr) {
					paths->push_back(std::move(n.path));
				}
			}
			return ret;
		}
	}

	const JSON*
	JSON::pointer(const String& ptr) const
	{
		return pointer_find(this, ptr);
	}

	JSON*
	JSON::pointer(const String& ptr)
	{
		return pointer_find(this, ptr);
	}

	JSON&
	JSON::pointer_create(const String& ptr)
	{
		JSON* node = this;
		for (const auto& token : pointer_tokens(ptr)) {
			int64_t i = (token == "-") ? -2 : pointer_index(token);
			if (node->is_null()) {
				// null becomes an array for an index or "-", else an object
				if (i != -1) {
					*node = Array<JSON>();
				} else {
					*node = AArray<JSON>();
				}
			}
			if (node->is_object()) {
				node = &(*node)[token];
			} else if (node->is_array()) {
				Array<JSON>& a = node->get_array();
				if (i == -2) {
					i = a.max + 1;
				}
				if (i < 0) {
					throw Error(S + "JSON pointer \"" + ptr + "\": \"" + token + "\" is no array index");
				}
				node = &a[(int)i];
			} else {
				throw Error(S + "JSON pointer \"" + ptr + "\": \"" + token + "\" below a value that is neither object nor array");
			}
		}
		return *node;
	}

	String
	JSON::pointer_escape(const String& token)
	{
		String ret;
		for (char c : token) {
			if (c == '~') {
				ret += "~0";
			} else if (c == '/') {
				ret += "~1";
			} else {
				ret.push_back(c);
			}
		}
		return ret;
	}

	std::vector<const JSON*>
	JSON::query(const String& path, std::vector<String>* paths) const
	{
		return path_query(this, path, paths);
	}

	std::vector<JSON*>
	JSON::query(const String& path, std::vector<String>* paths)
	{
		return path_query(this, path, paths);
	}

}
