// The JavaScriptCore side of WebPresetConverter.hpp: loads the converter bundle into a JSContext
// and calls its zebraConvertMilk for each preset.

#include "io/WebPresetConverter.hpp"

#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>

#include <chrono>
#include <condition_variable>
#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace gv::io {

namespace {

/// A preset converts in well under a second; this only stops a stuck converter hanging the export.
constexpr auto kConversionTimeout = std::chrono::seconds(10);

/// The bundle loaded into its own JavaScript context, or why it couldn't be.
struct LoadedConverter {
    JSContext* context = nil;
    JSValue* convert = nil; //!< zebraConvertMilk(milkText, finish).
    std::string failure;
};

auto ToString(NSString* text) -> std::string
{
    return text ? std::string(text.UTF8String) : std::string();
}

/// The last exception `context` raised, as a sentence, then cleared.
auto TakeException(JSContext* context) -> std::string
{
    JSValue* exception = context.exception;
    context.exception = nil;
    return exception ? ToString(exception.toString) : std::string();
}

auto LoadConverter(const std::filesystem::path& script) -> LoadedConverter
{
    LoadedConverter loaded;
    NSString* path = [NSString stringWithUTF8String:script.c_str()];
    NSString* source = [NSString stringWithContentsOfFile:path
                                                 encoding:NSUTF8StringEncoding
                                                    error:nil];
    if (!source)
    {
        loaded.failure = "Zebra's preset converter is missing (" + script.string() + ").";
        return loaded;
    }

    loaded.context = [[JSContext alloc] init];
    [loaded.context evaluateScript:source withSourceURL:[NSURL fileURLWithPath:path]];
    loaded.convert = loaded.context[@"zebraConvertMilk"];

    const auto exception = TakeException(loaded.context);
    if (!exception.empty() || loaded.convert.isUndefined)
        loaded.failure = "Zebra's preset converter didn't load: " + exception;
    return loaded;
}

/// Presets are usually UTF-8, but older ones are often Latin-1.
auto ToNSString(const std::string& text) -> NSString*
{
    NSString* utf8 = [[NSString alloc] initWithBytes:text.data()
                                              length:text.size()
                                            encoding:NSUTF8StringEncoding];
    if (utf8)
        return utf8;

    return [[NSString alloc] initWithBytes:text.data()
                                    length:text.size()
                                  encoding:NSISOLatin1StringEncoding];
}

/// Runs this thread's run loop until `answered` or the deadline passes.
void WaitForAnswer(const bool& answered)
{
    const auto deadline = std::chrono::steady_clock::now() + kConversionTimeout;
    while (!answered && std::chrono::steady_clock::now() < deadline)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.01, true);
}

auto ConvertWith(const LoadedConverter& loaded, const std::string& milkText)
    -> model::PresetConversion
{
    __block model::PresetConversion conversion{"", "the converter didn't answer."};
    __block bool answered = false;
    void (^finish)(NSString*, NSString*) = ^(NSString* json, NSString* failure) {
      conversion = {ToString(json), ToString(failure)};
      answered = true;
    };

    // The conversion is a promise, and its shader parser (WebAssembly) compiles on this thread's
    // run loop, so it may answer only after the call returns.
    [loaded.convert callWithArguments:@[ToNSString(milkText), finish]];
    WaitForAnswer(answered);

    const auto exception = TakeException(loaded.context);
    if (!exception.empty())
        return {"", exception};
    return conversion;
}

/// A thread that converts whatever presets other threads ask for, in turn.
class ConvertingThread
{
public:
    explicit ConvertingThread(model::ConvertPreset convert)
        : m_convert(std::move(convert))
        , m_thread([this] { ConvertWhenAsked(); })
    {
    }

    ~ConvertingThread()
    {
        {
            std::lock_guard lock(m_mutex);
            m_stopping = true;
        }
        m_asked.notify_all();
        m_thread.join();
    }

    auto Convert(const std::string& milkText) -> model::PresetConversion
    {
        std::packaged_task<model::PresetConversion()> job([&] { return m_convert(milkText); });
        auto converted = job.get_future();
        {
            std::lock_guard lock(m_mutex);
            m_jobs.push_back(std::move(job));
        }
        m_asked.notify_all();
        return converted.get();
    }

private:
    void ConvertWhenAsked()
    {
        std::unique_lock lock(m_mutex);
        while (true)
        {
            m_asked.wait(lock, [this] { return m_stopping || !m_jobs.empty(); });
            if (m_stopping)
                return;

            auto job = std::move(m_jobs.front());
            m_jobs.pop_front();
            lock.unlock();
            job();
            lock.lock();
        }
    }

    model::ConvertPreset m_convert;
    std::mutex m_mutex; //!< Guards the two below.
    std::deque<std::packaged_task<model::PresetConversion()>> m_jobs;
    bool m_stopping{false};
    std::condition_variable m_asked;
    std::thread m_thread; //!< Last: it uses the rest.
};

} // namespace

auto MakeWebPresetConverter(const std::filesystem::path& script) -> model::ConvertPreset
{
    auto loaded = std::make_shared<std::optional<LoadedConverter>>();

    return [script, loaded](const std::string& milkText) -> model::PresetConversion {
        @autoreleasepool
        {
            if (!loaded->has_value())
                *loaded = LoadConverter(script);

            const auto& converter = **loaded;
            if (!converter.failure.empty())
                return {"", converter.failure};
            return ConvertWith(converter, milkText);
        }
    };
}

auto MakePresetConverterForAnyThread(const std::filesystem::path& script) -> model::ConvertPreset
{
    auto converting = std::make_shared<ConvertingThread>(MakeWebPresetConverter(script));
    return [converting](const std::string& milkText) { return converting->Convert(milkText); };
}

} // namespace gv::io
