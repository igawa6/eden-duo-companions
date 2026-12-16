// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_research.h"

#if MLB_DEV // the research tools: only in the development module

#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

namespace MlbResearch {
namespace {

std::string Hex(std::uint64_t v) {
    char s[24];
    std::snprintf(s, sizeof s, "%llX", static_cast<unsigned long long>(v));
    return s;
}

void Log(const EdenDsmodHostApi& host, const std::string& line) {
    host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("MLB DSMod " + line).c_str());
}

std::string ReadUser(const EdenDsmodHostApi& host, const char* path) {
    const std::size_t size = host.read_romfs(host.userdata, path, 0, nullptr, 0);
    std::string text(size, '\0');
    if (!size || host.read_romfs(host.userdata, path, 0, text.data(), size) != size)
        return {};
    return text;
}

// a property's type and offset, searched through the object's class and its supers
bool Property(const MlbUe::Reflection& ue, std::uint64_t object, const std::string& prop, std::string& type, std::uint32_t& offset) {
    bool found = false;
    for (std::uint64_t cls = ue.Class(object); cls && !found; cls = ue.Super(cls))
        ue.Properties(cls, [&](const std::string& name, const std::string& t, std::uint32_t o) {
            if (!found && name == prop)
                found = true, type = t, offset = o;
        });
    return found;
}

// a field's value by its type: numbers, names, vectors, pointers (with the pointee's class and name), array sizes
std::string Value(const MlbUe::Reflection& ue, std::uint64_t object, const std::string& prop) {
    std::string type;
    std::uint32_t off{};
    if (!Property(ue, object, prop, type, off))
        return prop + "=?";
    const std::uint64_t at = object + off;
    std::uint8_t raw[16]{};
    ue.Read(at, raw, sizeof raw);
    float f[4];
    std::uint64_t p{};
    std::int32_t i[4];
    std::memcpy(f, raw, 16), std::memcpy(i, raw, 16), std::memcpy(&p, raw, 8);
    char s[160];
    if (type == "FloatProperty")
        std::snprintf(s, sizeof s, "%g", f[0]);
    else if (type == "IntProperty")
        std::snprintf(s, sizeof s, "%d", i[0]);
    else if (type == "ByteProperty" || type == "EnumProperty" || type == "BoolProperty")
        std::snprintf(s, sizeof s, "%u", raw[0]);
    else if (type == "NameProperty")
        std::snprintf(s, sizeof s, "%s", ue.Name(static_cast<std::uint32_t>(i[0])).c_str());
    else if (type == "StructProperty")
        std::snprintf(s, sizeof s, "(%g %g %g %g)", f[0], f[1], f[2], f[3]);
    else if (type == "ArrayProperty")
        std::snprintf(s, sizeof s, "[%d at %llX]", i[2], static_cast<unsigned long long>(p));
    else if (type.find("Object") != std::string::npos || type == "InterfaceProperty")
        std::snprintf(s, sizeof s, "%llX %s %s", static_cast<unsigned long long>(p), p ? ue.ObjectName(ue.Class(p)).c_str() : "",
                      p ? ue.ObjectName(p).c_str() : "");
    else
        std::snprintf(s, sizeof s, "%08X %08X %08X %08X", i[0], i[1], i[2], i[3]);
    return prop + "@" + Hex(off) + "=" + s;
}

void Query(const EdenDsmodHostApi& host, const MlbUe::Reflection& ue, const std::string& line) {
    std::istringstream in{line};
    std::string op, arg;
    in >> op >> arg;
    if (op == "field") {
        // field <object> <property>...: those fields' values
        const std::uint64_t object = std::stoull(arg, nullptr, 16);
        std::string out = "field " + arg + " " + ue.ObjectName(ue.Class(object)) + " " + ue.ObjectName(object);
        for (std::string prop; in >> prop;)
            out += " " + Value(ue, object, prop);
        Log(host, out);
    } else if (op == "each") {
        // each <class name> <property>...: every live object of exactly that class with those fields (no class defaults)
        std::vector<std::string> props;
        for (std::string prop; in >> prop;)
            props.push_back(prop);
        int shown = 0;
        const std::int32_t n = ue.Count();
        for (std::int32_t k = 0; k < n && shown < 300; ++k) {
            const std::uint64_t obj = ue.Object(k);
            if (!obj || ue.ObjectName(ue.Class(obj)) != arg || ue.ObjectName(obj).starts_with("Default__"))
                continue;
            ++shown;
            std::string out = "each " + Hex(obj) + " " + ue.ObjectName(obj) + " in " + ue.ObjectName(ue.Outer(obj));
            for (const auto& prop : props)
                out += " " + Value(ue, obj, prop);
            Log(host, out);
        }
        Log(host, "each " + arg + ": " + std::to_string(shown));
    } else if (op == "actor") {
        // actor <object>: an actor's root component and its relative location and rotation
        const std::uint64_t actor = std::stoull(arg, nullptr, 16);
        std::string type;
        std::uint32_t off{}, loc{}, rot{};
        std::uint64_t root{};
        if (!Property(ue, actor, "RootComponent", type, off) || !ue.Get(actor + off, root) || !root ||
            !Property(ue, root, "RelativeLocation", type, loc) || !Property(ue, root, "RelativeRotation", type, rot)) {
            Log(host, "actor " + arg + ": no root");
            return;
        }
        float v[3]{}, r[3]{};
        ue.Read(root + loc, v, sizeof v);
        ue.Read(root + rot, r, sizeof r);
        char s[200];
        std::snprintf(s, sizeof s, "actor %s %s root %llX %s at (%.1f %.1f %.1f) pitch %.1f yaw %.1f roll %.1f", arg.c_str(),
                      ue.ObjectName(ue.Class(actor)).c_str(), static_cast<unsigned long long>(root), ue.ObjectName(ue.Class(root)).c_str(),
                      v[0], v[1], v[2], r[0], r[1], r[2]);
        Log(host, s);
    } else if (op == "find") {
        int shown = 0;
        const std::int32_t n = ue.Count();
        for (std::int32_t i = 0; i < n && shown < 200; ++i) {
            const std::uint64_t obj = ue.Object(i);
            if (!obj)
                continue;
            const std::string name = ue.ObjectName(obj), cls = ue.ObjectName(ue.Class(obj));
            if (name.find(arg) == std::string::npos && cls.find(arg) == std::string::npos)
                continue;
            ++shown;
            Log(host, "find #" + std::to_string(i) + " " + Hex(obj) + " " + cls + " " + name + " outer " + ue.ObjectName(ue.Outer(obj)));
        }
        Log(host, "find " + arg + ": " + std::to_string(shown) + " of " + std::to_string(n) + " objects");
    } else if (op == "props") {
        const std::int32_t n = ue.Count();
        for (std::int32_t i = 0; i < n; ++i) {
            std::uint64_t cls = ue.Object(i);
            if (!cls || ue.ObjectName(cls) != arg)
                continue;
            for (int depth = 0; cls && depth < 12; ++depth, cls = ue.Super(cls)) {
                Log(host, "props " + ue.ObjectName(cls) + " " + Hex(cls));
                ue.Properties(cls, [&](const std::string& name, const std::string& type, std::uint32_t offset) {
                    Log(host, "  +" + Hex(offset) + " " + type + " " + name);
                });
            }
            return;
        }
        Log(host, "props " + arg + ": no such class");
    } else if (op == "dump") {
        std::uint64_t at = std::stoull(arg, nullptr, 16);
        std::string len;
        in >> len;
        const std::size_t n = std::min<std::size_t>(std::stoul(len, nullptr, 0), 0x400);
        std::vector<std::uint8_t> bytes(n);
        if (!ue.Read(at, bytes.data(), n)) {
            Log(host, "dump " + Hex(at) + ": unmapped");
            return;
        }
        for (std::size_t o = 0; o < n; o += 16) {
            std::string row = "dump " + Hex(at + o) + ":";
            for (std::size_t k = o; k < o + 16 && k < n; k += 4) {
                char w[12];
                std::snprintf(w, sizeof w, " %02X%02X%02X%02X", bytes[k + 3 < n ? k + 3 : k], bytes[k + 2 < n ? k + 2 : k],
                              bytes[k + 1 < n ? k + 1 : k], bytes[k]);
                row += w;
            }
            Log(host, row);
        }
    } else if (op == "main") {
        Log(host, "main " + Hex(host.main_base));
    } else if (op == "vfunc") {
        // vfunc <object> <slot offset>: the virtual function the object's vtable holds there, as main+offset
        const std::uint64_t object = std::stoull(arg, nullptr, 16);
        std::string slot;
        in >> slot;
        std::uint64_t vtable{}, fn{};
        if (ue.Get(object, vtable) && ue.Get(vtable + std::stoull(slot, nullptr, 16), fn))
            Log(host, "vfunc " + arg + "+" + slot + " = main+" + Hex(fn - host.main_base) + " (vtable main+" + Hex(vtable - host.main_base) + ")");
        else
            Log(host, "vfunc " + arg + ": unreadable");
    } else if (op == "poke") {
        // poke <address> <32-bit hex value>: a test write
        const std::uint64_t at = std::stoull(arg, nullptr, 16);
        std::string value;
        in >> value;
        const std::uint32_t v = static_cast<std::uint32_t>(std::stoul(value, nullptr, 16));
        const bool ok = host.write_memory && host.write_memory(host.userdata, at, &v, 4);
        Log(host, "poke " + arg + " = " + value + (ok ? " ok" : " failed"));
    } else if (op == "name") {
        Log(host, "name " + arg + " = " + ue.Name(static_cast<std::uint32_t>(std::stoul(arg, nullptr, 0))));
    }
}

} // namespace

bool Run(const EdenDsmodHostApi& host, std::string_view action, MlbUe::Reflection& ue, MlbUe::Reflection::Roots& roots) {
    if (!host.log || !host.read_romfs)
        return false;
    if (action == "ue_scan") {
        roots = MlbUe::Reflection::Scan(host, [&](const std::string& s) { Log(host, "ue_scan " + s); });
        const bool ok = ue.Attach(host, roots.name_blocks ? host.main_base + roots.name_blocks : 0,
                                  roots.object_array ? host.main_base + roots.object_array : 0);
        Log(host, "ue_scan done: " + std::string{ok ? "attached" : "not attached"} + ", names main+" + Hex(roots.name_blocks) +
                      ", objects main+" + Hex(roots.object_array) + ", " + std::to_string(ue.Count()) + " objects, name 1 = " +
                      ue.Name(1));
        return true;
    }
    if (action == "ue_query") {
        std::istringstream lines{ReadUser(host, "user:ue_query.txt")};
        for (std::string line; std::getline(lines, line);)
            if (!line.empty() && line[0] != '#')
                Query(host, ue, line);
        Log(host, "ue_query done");
        return true;
    }
    return false;
}

} // namespace MlbResearch

#endif // MLB_DEV
