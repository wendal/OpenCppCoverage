// OpenCppCoverage is an open source code coverage for C++.
// Copyright (C) 2014 OpenCppCoverage
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

#include "stdafx.h"
#include "Log.hpp"

#include <atomic>
#include <mutex>
#include <string>
#include <vector>

#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/ostream_sink.h>

namespace Tools
{
	namespace
	{
		constexpr const char* kLoggerName = "OpenCppCoverage";

		//---------------------------------------------------------------------
		spdlog::level::level_enum ToSpdlogLevel(LogLevel level)
		{
			switch (level)
			{
				case LogLevel::Trace:   return spdlog::level::trace;
				case LogLevel::Debug:   return spdlog::level::debug;
				case LogLevel::Info:    return spdlog::level::info;
				case LogLevel::Warning: return spdlog::level::warn;
				case LogLevel::Error:   return spdlog::level::err;
			}
			return spdlog::level::info;
		}

		//---------------------------------------------------------------------
		// Wide -> UTF-8 transcode using the same primitive Tool.cpp uses
		// elsewhere in the codebase (WideCharToMultiByte / CP_UTF8).
		std::string WideToUtf8(const std::wstring& w)
		{
			if (w.empty())
				return {};
			int len = ::WideCharToMultiByte(
			    CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
			    nullptr, 0, nullptr, nullptr);
			if (len <= 0)
				return {};
			std::string out(static_cast<size_t>(len), '\0');
			::WideCharToMultiByte(
			    CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
			    &out[0], len, nullptr, nullptr);
			return out;
		}

		//---------------------------------------------------------------------
		// Logger singleton. We keep our own shared_ptr because spdlog's
		// global registry is process-wide and we want to be polite about
		// it (other DLLs in the same process could be using spdlog too).
		std::shared_ptr<spdlog::logger>& MutableLogger()
		{
			static std::shared_ptr<spdlog::logger> instance =
			    spdlog::stdout_color_mt(kLoggerName);
			return instance;
		}

		spdlog::logger& Logger()
		{
			return *MutableLogger();
		}

		std::mutex& SinkMutex()
		{
			static std::mutex m;
			return m;
		}

		std::atomic<bool> g_enabled{true};
	}

	//-------------------------------------------------------------------------
	LogStream::LogStream(LogLevel level)
	    : level_(level)
	{
	}

	//-------------------------------------------------------------------------
	LogStream::~LogStream()
	{
		// Best-effort flush; never throw from a destructor.
		try
		{
			if (!g_enabled.load(std::memory_order_relaxed))
				return;

			auto wide = buffer_.str();
			if (wide.empty())
				return;
			// Trim a single trailing newline so spdlog adds exactly one.
			if (!wide.empty() && wide.back() == L'\n')
				wide.pop_back();

			Logger().log(ToSpdlogLevel(level_), WideToUtf8(wide));
		}
		catch (...)
		{
		}
	}

	//-------------------------------------------------------------------------
	void InitConsoleAndFileLog(const std::filesystem::path& logPath)
	{
		std::lock_guard<std::mutex> lock(SinkMutex());

		// Rebuild the logger with two sinks: a colorized console sink
		// and a basic file sink. We use the multi-sink ctor so they
		// share severity but render with different patterns.
		auto consoleSink = std::make_shared<
		    spdlog::sinks::stdout_color_sink_mt>();
		consoleSink->set_pattern("[%l] %v");

		auto fileSink = std::make_shared<
		    spdlog::sinks::basic_file_sink_mt>(
		        WideToUtf8(logPath.wstring()), /*truncate=*/true);
		fileSink->set_pattern("[%Y-%m-%d %H:%M:%S] [%l] %v");

		std::vector<spdlog::sink_ptr> sinks{consoleSink, fileSink};
		auto newLogger = std::make_shared<spdlog::logger>(
		    kLoggerName, sinks.begin(), sinks.end());
		newLogger->set_level(spdlog::level::info);
		newLogger->flush_on(spdlog::level::warn);

		// Swap the singleton; drop the old one from the registry so
		// future stdout_color_mt calls don't collide.
		spdlog::drop(kLoggerName);
		spdlog::register_logger(newLogger);
		MutableLogger() = std::move(newLogger);
	}

	//-------------------------------------------------------------------------
	void SetLoggerMinSeverity(LogLevel minSeverity)
	{
		Logger().set_level(ToSpdlogLevel(minSeverity));
	}

	//-------------------------------------------------------------------------
	void EnableLogger(bool isEnabled)
	{
		g_enabled.store(isEnabled, std::memory_order_relaxed);
	}

	//-------------------------------------------------------------------------
	// Test-only hook: redirect log output to a caller-owned ostringstream.
	// Used by the OpenCppCoverageTest integration harness to capture logs.
	void InitLoggerOstream(const std::shared_ptr<std::ostringstream>& ostr)
	{
		std::lock_guard<std::mutex> lock(SinkMutex());

		auto sink = std::make_shared<
		    spdlog::sinks::ostream_sink_mt>(*ostr, /*force_flush=*/true);
		sink->set_pattern("[%l] %v");

		auto newLogger = std::make_shared<spdlog::logger>(
		    kLoggerName, sink);
		newLogger->set_level(spdlog::level::info);
		newLogger->flush_on(spdlog::level::trace);

		spdlog::drop(kLoggerName);
		spdlog::register_logger(newLogger);
		MutableLogger() = std::move(newLogger);
	}
}
