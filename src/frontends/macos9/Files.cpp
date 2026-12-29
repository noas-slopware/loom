#include "Files.h"

#include "App.h"
#include "Dialog.h"

#include "base/Loop.h"
#include "base/Strings.h"
#include "base/os9/Syscalls.h"

#include <Navigation.h>

#include <algorithm>

namespace loom::macos9 {

namespace {

std::vector<std::string> g_extensions;

// The dialog has its own event loop: windows behind it are drawn and the connection is served from here.
pascal void events(NavEventCallbackMessage what, NavCBRecPtr p, void *)
{
    if (what != kNavCBEvent)
        return;
    if (const EventRecord *e = p->eventData.eventDataParms.event; e && (e->what == updateEvt || e->what == activateEvt))
        App::get().handle(*e);
    base::Loop::instance().runPending();
}

pascal Boolean wanted(AEDesc *item, void *info, void *, NavFilterModes)
{
    if (g_extensions.empty() || (item->descriptorType == typeFSS && static_cast<NavFileOrFolderInfo *>(info)->isFolder))
        return true;
    FSSpec spec;
    if (item->descriptorType == typeFSS) {   // a Mac's own files say what they are and may have no extension
        const OSType type = static_cast<NavFileOrFolderInfo *>(info)->fileAndFolder.fileInfo.finderInfo.fdType;
        const char *means = type == 'JPEG' ? "jpg" : type == 'PNGf' ? "png" : "";
        if (std::find(g_extensions.begin(), g_extensions.end(), means) != g_extensions.end())
            return true;
    }
    if (item->descriptorType != typeFSS || AEGetDescData(item, &spec, sizeof spec) != noErr)
        return true;
    const std::string name = base::toLowerAscii(std::string(reinterpret_cast<const char *>(spec.name) + 1, spec.name[0]));
    return std::any_of(g_extensions.begin(), g_extensions.end(), [&](const std::string &x) { return name.ends_with("." + x); });
}

NavDialogOptions options(const std::string &message)
{
    NavDialogOptions o;
    NavGetDefaultDialogOptions(&o);
    o.dialogOptionFlags = kNavNoTypePopup | kNavDontAutoTranslate | kNavDontAddTranslateItems;
    CopyCStringToPascal("Loom Legacy", o.clientName);
    CopyCStringToPascal(message.c_str(), o.message);
    return o;
}

std::vector<std::string> paths(NavReplyRecord &reply)
{
    std::vector<std::string> out;
    long n = 0;
    if (reply.validRecord)
        AECountItems(&reply.selection, &n);
    for (long i = 1; i <= n; ++i) {
        AEKeyword key;
        DescType type;
        FSSpec spec;
        FSRef ref;
        Size size;
        if (AEGetNthPtr(&reply.selection, i, typeFSS, &key, &type, &spec, sizeof spec, &size) == noErr && FSpMakeFSRef(&spec, &ref) == noErr)
            if (std::string path = base::os9::pathOf(ref); !path.empty())
                out.push_back(std::move(path));
    }
    NavDisposeReply(&reply);
    return out;
}

} // namespace

std::vector<std::string> chooseFiles(const std::string &message, const std::vector<std::string> &extensions, bool many)
{
    static const NavEventUPP eventUPP = NewNavEventUPP(events);
    static const NavObjectFilterUPP filterUPP = NewNavObjectFilterUPP(wanted);
    NavDialogOptions o = options(message);
    if (many)
        o.dialogOptionFlags |= kNavAllowMultipleFiles;
    g_extensions = extensions;
    NavReplyRecord reply{};
    if (NavGetFile(nullptr, &reply, &o, eventUPP, nullptr, filterUPP, nullptr, nullptr) != noErr)
        return {};
    return paths(reply);
}

bool saveFile(const std::string &message, const std::string &name, const std::string &bytes, OSType type, OSType creator)
{
    static const NavEventUPP eventUPP = NewNavEventUPP(events);
    NavDialogOptions o = options(message);
    CopyCStringToPascal(name.substr(0, 31).c_str(), o.savedFileName);
    NavReplyRecord reply{};
    if (NavPutFile(nullptr, &reply, &o, eventUPP, type, creator, nullptr) != noErr || !reply.validRecord)
        return true;
    AEKeyword key;
    DescType got;
    FSSpec spec;
    Size size;
    OSErr err = AEGetNthPtr(&reply.selection, 1, typeFSS, &key, &got, &spec, sizeof spec, &size);
    if (err == noErr) {
        // The dialog has asked about replacing. What is there keeps its place and gets new contents.
        err = FSpCreate(&spec, creator, type, reply.keyScript);
        const bool made = err == noErr;
        short file = 0;
        if (made || err == dupFNErr)
            err = FSpOpenDF(&spec, fsWrPerm, &file);
        if (err == noErr) {
            long n = long(bytes.size());
            err = SetEOF(file, 0);
            if (err == noErr)
                err = FSWrite(file, &n, bytes.data());
            if (const OSErr closed = FSClose(file); err == noErr)
                err = closed;
            FlushVol(nullptr, spec.vRefNum);
        }
        if (err == noErr)
            NavCompleteSave(&reply, kNavTranslateInPlace);
        else if (made)
            FSpDelete(&spec);
    }
    NavDisposeReply(&reply);
    if (err != noErr)
        ask("The file couldn't be saved.", err == dskFulErr ? "The disk is full." : err == wPrErr || err == vLckdErr ? "The disk is locked." : "Error " + std::to_string(err) + ".", {{"OK"}});
    return err == noErr;
}

std::string macPath(std::string path)
{
    for (char &c : path)
        c = c == '/' ? ':' : c == ':' ? '/' : c;
    return path.starts_with(':') ? path.substr(1) : path;
}

std::string chooseFolder(const std::string &message)
{
    static const NavEventUPP eventUPP = NewNavEventUPP(events);
    NavDialogOptions o = options(message);
    NavReplyRecord reply{};
    if (NavChooseFolder(nullptr, &reply, &o, eventUPP, nullptr, nullptr) != noErr)
        return {};
    const auto all = paths(reply);
    return all.empty() ? std::string() : all.front();
}

} // namespace loom::macos9
