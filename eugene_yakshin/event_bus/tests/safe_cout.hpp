#pragma once

#include <iostream>
#include <sstream>
#include <mutex>
#include <string>
#include <thread>


namespace event_bus::tests { 
    
// <syncstream> is not supported on latest clang++ :/
    
inline std::mutex cout_mutex;
inline std::mutex cerr_mutex;

class safe_stream {
    std::ostringstream buffer_;
    std::mutex& mutex_;
    std::ostream& stream_;
    
public:
    safe_stream(std::ostream& stream, std::mutex& mutex) 
        : mutex_(mutex), stream_(stream) {}
    
    ~safe_stream() {
        std::lock_guard<std::mutex> lock(mutex_);
        stream_ << buffer_.str();
        stream_.flush();
    }
    
    template<typename T>
    safe_stream& operator<<(T&& value) {
        buffer_ << std::forward<T>(value);
        return *this;
    }
    
    safe_stream& operator<<(std::ostream& (*manip)(std::ostream&)) {
        buffer_ << manip;
        return *this;
    }
}; // class safe_stream

inline auto safe_cout() { return safe_stream(std::cout, cout_mutex); }
inline auto safe_cerr() { return safe_stream(std::cerr, cerr_mutex); }
    
} // namespace event_bus::tests