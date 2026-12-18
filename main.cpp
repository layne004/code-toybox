#include "Log.h"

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