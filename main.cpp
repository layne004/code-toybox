#include "Log.h"

#define LOG_DEBUG(content) Logger::getInstance().log(LogEvent{content, LogLevel::DEBUG, __LINE__, __FILE__})
#define LOG_INFO(content) Logger::getInstance().log(LogEvent{content, LogLevel::INFO, __LINE__, __FILE__})
#define LOG_WARN(content) Logger::getInstance().log(LogEvent{content, LogLevel::WARN, __LINE__, __FILE__})
#define LOG_ERROR(content) Logger::getInstance().log(LogEvent{content, LogLevel::ERROR, __LINE__, __FILE__})
#define LOG_FATAL(content) Logger::getInstance().log(LogEvent{content, LogLevel::FATAL, __LINE__, __FILE__})

int main() {

	LogFormatter::ptr ff = std::make_shared<LogFormatter>("%m%n");

	std::shared_ptr<StdoutAppender> sa = std::make_shared<StdoutAppender>();
	std::shared_ptr<FileAppender> fa = std::make_shared<FileAppender>("log.txt",ff);

	Logger::getInstance().addAppender(sa);
	Logger::getInstance().addAppender(fa);

	LOG_DEBUG("This is a debug message.1");
	LOG_INFO("This is a info message.2");
	LOG_ERROR("This is a error message.3");

	return 0;
}