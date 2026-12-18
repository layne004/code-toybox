// goal: a simple logger with stdout/file output and multiple log levels(info, debug, error)
#pragma once
#include <string>
#include <iostream>
#include <fstream>
#include <vector>
#include <algorithm>
#include <memory>
#include <ctime>
#include <mutex>
#include <atomic>

// Independent diagnostic channel for the logger itself
// Never routed through Logger (that would recurse)
// Declared here because several inline members below call it
enum class DiagnosticLevel{WARN, ERROR};

void reportDiagnostic(DiagnosticLevel level,
	const char* source,
	const std::string& msg,
	const std::string& ctx = std::string());

enum class LogLevel {
	DEBUG = 0,
	INFO = 100,
	WARN = 200,
	ERROR = 300,
	FATAL = 400
};

/**
 * A class represent LogEvent which contains log content, level, line number and filename.
 * A data class produces no output, throws no exception.Error are either expressed through return value or handled at the boundary.
 */
class LogEvent {
public:
	LogEvent(const std::string& content, LogLevel level, int line, 
		const std::string& filename="", const std::string& func = "")
		: m_content(content), m_level(level), m_line(line), m_filename(filename), m_func(func), m_time(std::time(nullptr))
	{
	}
	LogLevel getLevel() const { return m_level; }

	std::string getLevelString() const {
		switch (m_level) {
		case LogLevel::DEBUG:
			return "DEBUG";
		case LogLevel::INFO:
			return "INFO";
		case LogLevel::WARN:
			return "WARN";
		case LogLevel::ERROR:
			return "ERROR";
		case LogLevel::FATAL:
			return "FATAL";
		default:
			return "UNKNOWN";
		}
	}

	const std::string& getContent()const { return m_content; }

	int getLine()const { return m_line; }

	const std::string& getFilename()const { return m_filename; }

	const std::string& getFuncName()const { return m_func; }

	std::time_t getTime()const { return m_time; }

private:
	std::string m_content;
	LogLevel m_level;
	int m_line;
	std::string m_filename;
	std::string m_func;
	std::time_t m_time;
};

/**
 * A class that takes responsibility for the format.
 */
class LogFormatter {
public:
	typedef std::shared_ptr<LogFormatter> ptr;
	LogFormatter(const std::string& pattern = "%d%T[%p]%T%F%T%f:%l%T%m%n");

	std::string format(const LogEvent& event)const;

	bool isError() const{ return m_error; }

public:
	class FormatItem {
	public:
		typedef std::shared_ptr<FormatItem> ptr;

		virtual ~FormatItem() {};

		virtual void format(std::ostream& os, const LogEvent& event)const = 0;
	};

private:
	void init();

private:
	bool m_error = false;
	std::string m_pattern;
	std::vector<FormatItem::ptr> m_items;
};

/**
 * A class which outputs the formatted content to specific location.
 */
class LogAppender {
public:
	typedef std::shared_ptr<LogAppender> ptr;
	LogAppender(LogFormatter::ptr formatter);

	virtual void log(const LogEvent& event) = 0;

	/* Formatter is determined when Appender is initialized and cannot be modified during runtime.
	void setFormatter(LogFormatter::ptr formatter) {
		m_formatter = formatter;
	}*/

	LogFormatter::ptr getFormatter()const {
		return m_formatter;
	}

	virtual ~LogAppender() = default;

protected:
	LogFormatter::ptr m_formatter;
};

class StdoutAppender : public LogAppender {
public:
	StdoutAppender(LogFormatter::ptr formatter = nullptr);

	void log(const LogEvent& event) override {
		std::lock_guard<std::mutex> lock(m_mutex);
		std::cout << m_formatter->format(event);
	}
private:
	std::mutex m_mutex;
};

class FileAppender : public LogAppender {
public:
	FileAppender(const std::string& filepath, LogFormatter::ptr formatter = nullptr);

	void log(const LogEvent& event) override {
		if (m_openerror)
			return;
		std::lock_guard<std::mutex> lock(m_mutex);
		m_fs << m_formatter->format(event);
		if (m_fs.fail()) {
			//std::cerr << "[Error] FileAppender::log() " << "write failed" << std::endl;
			reportDiagnostic(DiagnosticLevel::ERROR, "FileAppender::log", "write failed");
		}
	}
private:
	std::mutex m_mutex;
	std::fstream m_fs;
	std::string m_filepath;
	bool m_openerror = false;
};
	
/**
 * A class responsible for outputting based on level.
 */
class Logger {
public:
	static Logger& getInstance() {
		static Logger instance(LogLevel::DEBUG);
		return instance;
	}

	bool shouldLog(LogLevel event_level) const{
		return event_level >= m_level.load();
	}
	
	void log(const LogEvent& event)
	{
		std::vector<LogAppender::ptr> tmp_appenders;
		if (!shouldLog(event.getLevel()))
				return;
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			
			tmp_appenders = m_appenders;
		}

		for (auto& appender : tmp_appenders) {
			appender->log(event);
		}
		
	}

	void setLevel(LogLevel level) {
		m_level.store(level);
	}
	
	LogLevel getLevel() const{
		return m_level.load();
	}

	void addAppender(LogAppender::ptr appender) {
		if (appender == nullptr) {
			//std::cerr << "Appender is null." << std::endl;
			reportDiagnostic(DiagnosticLevel::WARN, "Logger::addAppender", "appender is null");
			return;
		}
		
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			if (std::find(m_appenders.begin(), m_appenders.end(), appender) != m_appenders.end()) {
				//std::cerr << "This appender has already existed." << std::endl;
				reportDiagnostic(DiagnosticLevel::WARN, "Logger::addAppender", "appender has already existed");
				return;
			}
			m_appenders.push_back(appender);
		}
		
	}

	void delAppender(LogAppender::ptr appender) {
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			auto it = std::find(m_appenders.begin(), m_appenders.end(), appender);
			if (it != m_appenders.end()){
				m_appenders.erase(it);
				return;
			}
		}
		//std::cerr << "There is no such appender in the logger." << std::endl;
		reportDiagnostic(DiagnosticLevel::WARN, "Logger::delAppender", "there is no such appender in the logger");
	}

private:
	Logger(LogLevel level) :m_level(level) {}

private:
	std::atomic<LogLevel> m_level;

	// why vector? After initialization of the logger, the appenders are not frequently added or deleted and the main operation is to iterate.
	// why ptr? There is object slicing problem when a derived-class object is used as a base-class object by value.
	std::vector<LogAppender::ptr> m_appenders;

	// if multi-thread
	std::mutex m_mutex;
};

#define LOG_AT(level, content) \
do{							   \
	if(Logger::getInstance().shouldLog(level)){		  \
		 Logger::getInstance().log(LogEvent{content, level, __LINE__, __FILE__, __func__});  \
	}	   \
} while (false)

#define LOG_DEBUG(content) LOG_AT(LogLevel::DEBUG, content)
#define LOG_INFO(content) LOG_AT(LogLevel::INFO, content)
#define LOG_WARN(content) LOG_AT(LogLevel::WARN, content)
#define LOG_ERROR(content) LOG_AT(LogLevel::ERROR, content)
#define LOG_FATAL(content) LOG_AT(LogLevel::FATAL, content)
