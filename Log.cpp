#include "Log.h"
#include <map>
#include <functional>
#include <sstream>
#include <utility>
#include <cerrno>
#include <iomanip>

// anonymous namespace cannot accessed from outside
namespace {
	std::mutex& diagnosticMutex() {
		static std::mutex m;
		return m;
	}

	std::ostream*& diagnosticSink() {
		static std::ostream* sink = &std::cerr;
		return sink;
	}

	void setDiagnosticSink(std::ostream* sink) {
		if (sink == nullptr)
			return;
		std::lock_guard<std::mutex> lock(diagnosticMutex());
		diagnosticSink() = sink;
	}

	const char* LevelLabel(DiagnosticLevel level) {
		return level == DiagnosticLevel::ERROR ? "ERROR" : "WARN";
	}
}

void reportDiagnostic(DiagnosticLevel level,
	const char* source,
	const std::string& msg,
	const std::string& ctx) 
{
	std::lock_guard<std::mutex> lock(diagnosticMutex());
	std::ostream& os = *diagnosticSink();
	os << '[' << LevelLabel(level) << "] " << source << ": " << msg;
	if (!ctx.empty()) {
		os << " | " << ctx;
	}

	os << '\n';
}

LogAppender::LogAppender(LogFormatter::ptr formatter) 
:m_formatter(formatter? std::move(formatter) : std::make_shared<LogFormatter>())
{

}

StdoutAppender::StdoutAppender(LogFormatter::ptr formatter)
	:LogAppender(formatter ? std::move(formatter) : std::make_shared<LogFormatter>())
{

}

FileAppender::FileAppender(const std::string& filepath, LogFormatter::ptr formatter)
	:LogAppender(formatter ? std::move(formatter) : std::make_shared<LogFormatter>()),
	m_filepath(filepath)
{
	m_fs.open(m_filepath, std::ios::out | std::ios::app);
	if (!m_fs.is_open()) {
		//std::cerr << "[ERROR] FileAppender(...) Unable to open file: " <<m_filepath<< std::endl;
		reportDiagnostic(DiagnosticLevel::ERROR, "FileAppender::FileAppender", "Unable to open file", m_filepath);
		m_openerror = true;
	}
}

class MessageFormatItem:public LogFormatter::FormatItem{
public:
	MessageFormatItem() {}
	void format(std::ostream& os, const LogEvent& event)const override{
		os << event.getContent();
	}
};

class LevelFormatItem:public LogFormatter::FormatItem{
public:
	LevelFormatItem() {}
	void format(std::ostream& os, const LogEvent& event)const override {
		os << event.getLevelString();
	}
};

class DateTimeFormatItem :public LogFormatter::FormatItem {
public:
	DateTimeFormatItem() {}
	void format(std::ostream& os, const LogEvent& event)const override {
		std::time_t t = event.getTime();
		std::tm now_tm{};

		if (localtime_s(&now_tm, &t) != 0) {
			//std::cerr << "[Error] DateTimeFormatItem::format() " << " localtime error" << std::endl;
			reportDiagnostic(DiagnosticLevel::ERROR, "DateTimeFormatItem::format", "localtime error");
			return;
		}

		std::ostringstream oss;
		// use put_time instead of strftime, then we can get rid of buffer
		oss << std::put_time(&now_tm, "%Y-%m-%d %H:%M:%S");
		if (!oss) {
			reportDiagnostic(DiagnosticLevel::ERROR, "DateTimeFormatItem::format",
				"put_time failed");
			return;
		}

		os << oss.str();
	}
};

class FileNameFormatItem :public LogFormatter::FormatItem {
public:
	FileNameFormatItem() {}
	void format(std::ostream& os, const LogEvent& event)const override {
		os << event.getFilename();
	}
};

class FuncNameFormatItem :public LogFormatter::FormatItem {
public:
	FuncNameFormatItem() {}
	void format(std::ostream& os, const LogEvent& event)const override {
		os << event.getFuncName();
	}
};

class LineFormatItem :public LogFormatter::FormatItem {
public:
	LineFormatItem() {}
	void format(std::ostream& os, const LogEvent& event)const override {
		os << event.getLine();
	}
};

class NewLineFormatItem :public LogFormatter::FormatItem {
public:
	NewLineFormatItem() {}
	void format(std::ostream& os, const LogEvent& event)const override {
		os << std::endl;
	}
};

class TabFormatItem :public LogFormatter::FormatItem {
public:
	TabFormatItem() {}
	void format(std::ostream& os, const LogEvent& event)const override {
		os << "\t";
	}
};

class PercentSignFormatItem :public LogFormatter::FormatItem {
public:
	PercentSignFormatItem() {}
	void format(std::ostream& os, const LogEvent& event)const override {
		os << "%";
	}
};

class StringFormatItem :public LogFormatter::FormatItem {
public:
	StringFormatItem(const std::string& str):m_str(str) {}
	void format(std::ostream& os, const LogEvent& event)const override {
		os << m_str;
	}
private:
	std::string m_str;
};

LogFormatter::LogFormatter(const std::string& pattern)
	:m_pattern(pattern)
{
	init();
}

// single '%' at the end of the pattern is defaulted to be ignored.(to optimize?)
void LogFormatter::init() {
	// Each format template item counts as one pattern.
	// Elements in patterns are pairs: if the int is 0, the item is a plain string;
	// if it is 1,  the item needs to be escaped.
	std::vector<std::pair<int, std::string>> patterns;

	// whether we are currently parsing a plain string
	bool parse_string = true;

	// Temporary storage for a plain string
	// before the loop, tmp presents string before format item
	// after the loop, tmp presents string after format item
	std::string tmp;

	size_t i = 0;
	while (i < m_pattern.size()) {
		char ch = m_pattern[i++];
		if (ch == '%') {
			if (parse_string) {
				if (!tmp.empty()) {
					patterns.push_back(std::make_pair(0, tmp));
				}
				tmp.clear();
				parse_string = false;
			}
			else {
				// for situation: %%, output %
				patterns.push_back(std::make_pair(1, std::string(1,ch)));
				parse_string = true;
			}
		}
		else {
			if (parse_string) {
				tmp += ch;
			}
			else {
				patterns.push_back(std::make_pair(1, std::string(1, ch)));
				parse_string = true;
			}
		}

	}

	if (!tmp.empty()) {
		patterns.push_back(std::make_pair(0, tmp));
	}

	static std::map<std::string, std::function<FormatItem::ptr()>> s_format_items = {
#define XX(str, C) {#str, [](){return FormatItem::ptr(new C());}}

		XX(m, MessageFormatItem),
		XX(T, TabFormatItem),
		XX(f, FileNameFormatItem),
		XX(F, FuncNameFormatItem),
		XX(l, LineFormatItem),
		XX(p, LevelFormatItem),
		XX(d, DateTimeFormatItem),
		XX(n, NewLineFormatItem),
		XX(%, PercentSignFormatItem),

#undef XX
	};

	for (auto& v : patterns) {
		if (v.first == 0) {
			m_items.push_back(FormatItem::ptr(new StringFormatItem(v.second)));
		}
		else {
			auto it = s_format_items.find(v.second);
			if (it == s_format_items.end()) {
				// invalid formatItem
				std::string msg = "%" + v.second + " is invalid";
				std::string ctx = "pattern=\"" + m_pattern + "\"";
				reportDiagnostic(DiagnosticLevel::ERROR, "LogFormatter::init", msg, ctx);

				m_error = true;
				// keep invalid format item as plain str.
				m_items.push_back(FormatItem::ptr(new StringFormatItem("%"+v.second)));
			}
			else {
				m_items.push_back(it->second());
			}
		}
	}

}

std::string LogFormatter::format(const LogEvent& event)const
{
	std::stringstream ss;
	for (auto& v : m_items) {
		v->format(ss, event);
	}
	return ss.str();
}
