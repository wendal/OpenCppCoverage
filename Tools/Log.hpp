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

#pragma once

#include <set>
#include <iosfwd>
#include <sstream>
#include <memory>
#include <filesystem>

#include "ToolsExport.hpp"

namespace Tools
{
	//-------------------------------------------------------------------------
	// Severity, mirrors what the boost::log::trivial::severity_level set
	// gave us. Defined here so callers don't have to depend on spdlog
	// (which is now an internal implementation detail of Log.cpp).
	enum class LogLevel
	{
		Trace,
		Debug,
		Info,
		Warning,
		Error,
	};

	//-------------------------------------------------------------------------
	// Lifetime-of-full-expression stream adapter. A LOG_INFO << ... call
	// constructs one of these as a temporary; everything streamed into it
	// is buffered in a wide ostringstream, and the dtor pushes the line
	// to spdlog (UTF-8 transcoded).
	//
	// The class is intentionally header-only and template-friendly so
	// every existing `LOG_INFO << anything` call site keeps working
	// without modification.
	class TOOLS_DLL LogStream
	{
	public:
		explicit LogStream(LogLevel level);
		LogStream(LogStream&&) = default;
		~LogStream();

		LogStream(const LogStream&) = delete;
		LogStream& operator=(const LogStream&) = delete;

		// Access to the underlying wide buffer for the streaming operator.
		std::wostringstream& Buffer() { return buffer_; }

	private:
		LogLevel level_;
		std::wostringstream buffer_;
	};

	//-------------------------------------------------------------------------
	// Generic forwarding overload: anything that knows how to stream
	// into a std::wostream Just Works.
	template <typename T>
	LogStream& operator<<(LogStream& s, T&& value)
	{
		s.Buffer() << std::forward<T>(value);
		return s;
	}

	// Same overload for rvalue LogStream (the macros below produce
	// temporaries). Without this, `LOG_INFO << "x" << "y"` would fail
	// to match because the first `<<` returns by-reference and binds
	// only to lvalues in some compilers.
	template <typename T>
	LogStream&& operator<<(LogStream&& s, T&& value)
	{
		s.Buffer() << std::forward<T>(value);
		return std::move(s);
	}

	//-------------------------------------------------------------------------
	// std::set<T> pretty-printer; preserved verbatim from the old
	// boost::log::wformatting_ostream overload, only the target stream
	// type changes.
	template <typename Collection>
	std::wostream& LogCollection(std::wostream& ostr, const Collection& collection)
	{
		ostr << L'[';
		for (auto it = collection.begin(); it != collection.end(); ++it)
		{
			if (it != begin(collection))
				ostr << L", ";
			ostr << *it;
		}
		ostr << L']';
		return ostr;
	}

	template <typename T>
	std::wostream& operator<<(std::wostream& ostr, const std::set<T>& values)
	{
		return LogCollection(ostr, values);
	}

	//-------------------------------------------------------------------------
	void TOOLS_DLL InitConsoleAndFileLog(const std::filesystem::path& logPath);
	void TOOLS_DLL SetLoggerMinSeverity(LogLevel minSeverity);
	void TOOLS_DLL EnableLogger(bool isEnabled);
	void TOOLS_DLL InitLoggerOstream(const std::shared_ptr<std::ostringstream>& ostr);
}

//-----------------------------------------------------------------------------
// The five public macros. Each is a fresh temporary LogStream whose
// destructor at the end of the full-expression flushes the line.
#define LOG_TRACE   ::Tools::LogStream(::Tools::LogLevel::Trace)
#define LOG_DEBUG   ::Tools::LogStream(::Tools::LogLevel::Debug)
#define LOG_INFO    ::Tools::LogStream(::Tools::LogLevel::Info)
#define LOG_WARNING ::Tools::LogStream(::Tools::LogLevel::Warning)
#define LOG_ERROR   ::Tools::LogStream(::Tools::LogLevel::Error)
