#include "app/macos/FileDialog.hpp"

#include <algorithm>

#import <AppKit/AppKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

namespace gv::app {

namespace {

auto RunPanel(NSOpenPanel* panel) -> std::optional<std::filesystem::path>
{
    NSWindow* keyWindow = [NSApp keyWindow];
    const NSModalResponse response = [panel runModal];
    [keyWindow makeKeyAndOrderFront:nil];
    if (response != NSModalResponseOK || panel.URL == nil)
    {
        return std::nullopt;
    }
    return std::filesystem::path(panel.URL.path.UTF8String);
}

/// Limits `panel` to files with these extensions (none: any file).
void AllowExtensions(NSOpenPanel* panel, const std::vector<std::string>& extensions)
{
    if (extensions.empty())
        return;
    NSMutableArray<UTType*>* types = [NSMutableArray array];
    for (const auto& extension : extensions)
    {
        if (UTType* type = [UTType typeWithFilenameExtension:@(extension.c_str())])
            [types addObject:type];
    }
    panel.allowedContentTypes = types;
    // macOS claims ".fs" for file-system plug-in bundles, so an isf.video download (a folder
    // named "X.fs" holding "X.fs.fs") shows as one greyed-out package. Let the panel open it.
    if (std::find(extensions.begin(), extensions.end(), "fs") != extensions.end())
        panel.treatsFilePackagesAsDirectories = YES;
}

} // namespace

auto ChooseFile(const std::string& title, const std::vector<std::string>& extensions) -> std::optional<std::filesystem::path>
{
    @autoreleasepool
    {
        NSOpenPanel* panel = [NSOpenPanel openPanel];
        panel.title = @(title.c_str());
        panel.canChooseFiles = YES;
        panel.canChooseDirectories = NO;
        panel.allowsMultipleSelection = NO;
        AllowExtensions(panel, extensions);
        return RunPanel(panel);
    }
}

auto ChooseFiles(const std::string& title, const std::vector<std::string>& extensions) -> std::vector<std::filesystem::path>
{
    @autoreleasepool
    {
        NSOpenPanel* panel = [NSOpenPanel openPanel];
        panel.title = @(title.c_str());
        panel.canChooseFiles = YES;
        panel.canChooseDirectories = NO;
        panel.allowsMultipleSelection = YES;
        AllowExtensions(panel, extensions);
        NSWindow* keyWindow = [NSApp keyWindow];
        const NSModalResponse response = [panel runModal];
        [keyWindow makeKeyAndOrderFront:nil];
        std::vector<std::filesystem::path> files;
        if (response == NSModalResponseOK)
        {
            for (NSURL* url in panel.URLs)
                files.emplace_back(url.path.UTF8String);
        }
        return files;
    }
}

auto ChooseFolder(const std::string& title) -> std::optional<std::filesystem::path>
{
    @autoreleasepool
    {
        NSOpenPanel* panel = [NSOpenPanel openPanel];
        panel.title = @(title.c_str());
        panel.canChooseFiles = NO;
        panel.canChooseDirectories = YES;
        panel.allowsMultipleSelection = NO;
        return RunPanel(panel);
    }
}

auto ChooseSaveFile(const std::string& title,
                    const std::string& defaultName,
                    const std::string& extension,
                    const std::filesystem::path& folder) -> std::optional<std::filesystem::path>
{
    @autoreleasepool
    {
        NSSavePanel* panel = [NSSavePanel savePanel];
        panel.title = @(title.c_str());
        panel.nameFieldStringValue = @(defaultName.c_str());

        UTType* type = [UTType typeWithFilenameExtension:@(extension.c_str())];
        if (type != nil)
            panel.allowedContentTypes = @[type];

        std::error_code error;
        const bool folderExists = !folder.empty() && std::filesystem::is_directory(folder, error);
        if (folderExists)
            panel.directoryURL = [NSURL fileURLWithPath:@(folder.c_str()) isDirectory:YES];

        NSWindow* keyWindow = [NSApp keyWindow];
        const NSModalResponse response = [panel runModal];
        [keyWindow makeKeyAndOrderFront:nil];

        const bool chosen = response == NSModalResponseOK && panel.URL != nil;
        if (!chosen)
            return std::nullopt;

        return std::filesystem::path(panel.URL.path.UTF8String);
    }
}

auto AskToSaveChanges(const std::string& documentName) -> SaveChoice
{
    @autoreleasepool
    {
        NSAlert* alert = [[NSAlert alloc] init];
        alert.messageText = [NSString stringWithFormat:@"Do you want to save the changes you made to \u201c%s\u201d?", documentName.c_str()];
        alert.informativeText = @"Your changes will be lost if you don't save them.";
        [alert addButtonWithTitle:@"Save"];
        [alert addButtonWithTitle:@"Cancel"];
        [alert addButtonWithTitle:@"Don't Save"];
        NSWindow* keyWindow = [NSApp keyWindow];
        const NSModalResponse response = [alert runModal];
        [keyWindow makeKeyAndOrderFront:nil];
        if (response == NSAlertFirstButtonReturn)
            return SaveChoice::Save;
        if (response == NSAlertThirdButtonReturn)
            return SaveChoice::DontSave;
        return SaveChoice::Cancel;
    }
}

void ShowAlert(const std::string& title, const std::string& message)
{
    @autoreleasepool
    {
        NSAlert* alert = [[NSAlert alloc] init];
        alert.messageText = @(title.c_str());
        alert.informativeText = @(message.c_str());

        NSWindow* keyWindow = [NSApp keyWindow];
        [alert runModal];
        [keyWindow makeKeyAndOrderFront:nil];
    }
}

void RevealInFinder(const std::filesystem::path& file)
{
    @autoreleasepool
    {
        [[NSWorkspace sharedWorkspace] activateFileViewerSelectingURLs:@[[NSURL fileURLWithPath:@(file.c_str())]]];
    }
}

void OpenWithDefaultApp(const std::filesystem::path& file)
{
    @autoreleasepool
    {
        [[NSWorkspace sharedWorkspace] openURL:[NSURL fileURLWithPath:@(file.c_str())]];
    }
}

void OpenInBrowser(const std::string& address)
{
    @autoreleasepool
    {
        [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:@(address.c_str())]];
    }
}

} // namespace gv::app
