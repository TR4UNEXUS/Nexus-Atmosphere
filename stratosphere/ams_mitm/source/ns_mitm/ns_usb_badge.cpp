// SPDX-License-Identifier: GPL-2.0-only
#include <stratosphere.hpp>
#include <string_view>
#include "ns_am_mitm_service.hpp"
#include "badge_format.hpp"
#include "ns_handoff_trace.hpp"
#include "../amsmitm_fs_utils.hpp"

namespace ams::mitm::ns {
namespace {
    // One bounded scratch buffer; no JPEG codec, USB IPC, NCM scan or worker
    // wait in the HOME path. These files are already-rendered physical SD data.
    constinit os::SdkMutex g_badge_mutex;
    alignas(16) u8 g_badge_jpeg[nexus_badge::MaxJpeg];

    // All override reads use the existing scratch space under g_badge_mutex.
    u32 ReadOverride(ncm::ProgramId id, const char *name, size_t limit) {
        char path[96];
        util::SNPrintf(path, sizeof(path), "/atmosphere/contents/%016llx/%s",
                       static_cast<unsigned long long>(id.value), name);
        FsFile file{};
        if (R_FAILED(mitm::fs::OpenSdFile(&file, path, FsOpenMode_Read))) {
            return 0;
        }
        ON_SCOPE_EXIT { fsFileClose(&file); };

        s64 length{};
        if (R_FAILED(fsFileGetSize(&file, &length)) || length <= 0 ||
            length > static_cast<s64>(limit) || length > static_cast<s64>(sizeof(g_badge_jpeg))) {
            return 0;
        }
        const auto size = static_cast<u32>(length);
        u64 read_size{};
        if (R_FAILED(fsFileRead(&file, 0, g_badge_jpeg, size, FsReadOption_None, &read_size)) ||
            read_size != size) {
            return 0;
        }
        return size;
    }

    std::string_view TrimOverride(std::string_view s) {
        constexpr auto Ws = " \t\r";
        const auto start = s.find_first_not_of(Ws);
        if (start == s.npos) return {};
        return s.substr(start, s.find_last_not_of(Ws) - start + 1);
    }

    // Reject invalid UTF-8 and control characters. Never split a multi-byte character.
    bool ValidOverride(std::string_view s, size_t capacity) {
        if (s.empty() || s.size() >= capacity) return false;
        for (size_t i = 0; i < s.size();) {
            const auto first = static_cast<u8>(s[i++]);
            if (first < 0x20 || first == 0x7f) return false;
            if (first < 0x80) continue;
            if (first < 0xc2 || first > 0xf4) return false;
            const size_t count = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
            if (s.size() - i < count) return false;
            const auto next = static_cast<u8>(s[i]);
            if ((first == 0xe0 && next < 0xa0) || (first == 0xed && next >= 0xa0) ||
                (first == 0xf0 && next < 0x90) || (first == 0xf4 && next >= 0x90)) return false;
            for (size_t j = 0; j < count; ++j) {
                if ((static_cast<u8>(s[i++]) & 0xc0) != 0x80) return false;
            }
        }
        return true;
    }

    void ApplyMetadata(u8 *nacp, std::string_view ini) {
        if (ini.find('\0') != ini.npos) return;
        if (ini.starts_with("\xef\xbb\xbf")) ini.remove_prefix(3);

        std::string_view name, author, version;
        bool active = false, has_author = false;
        while (!ini.empty()) {
            const auto end = ini.find('\n');
            const auto line = TrimOverride(ini.substr(0, end));
            ini.remove_prefix(end == ini.npos ? ini.size() : end + 1);
            if (line.empty() || line.front() == ';' || line.front() == '#') continue;
            if (line.front() == '[') {
                if (active) break;
                active = line == "[override_nacp]";
                continue;
            }
            const auto eq = line.find('=');
            if (!active || eq == line.npos) continue;
            const auto key = TrimOverride(line.substr(0, eq));
            const auto value = TrimOverride(line.substr(eq + 1));
            if (key == "name") name = value;
            if (key == "author") {
                has_author = true;
                author = value;
            }
            if (key == "display_version") version = value;
        }

        // Match sys-icon's paired name/author update. A complete replacement
        // defines all 16 classic entries, including for previously packed titles.
        constexpr size_t Name = 0x200, Author = 0x100, Stride = Name + Author;
        constexpr size_t TitleFormat = 0x3215, Version = 0x3060, VersionSize = 0x10;
        static_assert(16 * Stride == 0x3000 && TitleFormat < nexus_badge::NacpSize);
        static_assert(Version + VersionSize <= nexus_badge::NacpSize);
        // An explicit empty author is allowed. A missing key leaves the pair alone.
        if (nacp[TitleFormat] <= 1 && ValidOverride(name, Name) && has_author &&
            (author.empty() || ValidOverride(author, Author))) {
            std::memset(nacp, 0, 16 * Stride);
            for (size_t i = 0; i < 16; ++i) {
                std::memcpy(nacp + i * Stride, name.data(), name.size());
                if (!author.empty()) {
                    std::memcpy(nacp + i * Stride + Name, author.data(), author.size());
                }
            }
            nacp[TitleFormat] = 0;
        }
        if (ValidOverride(version, VersionSize)) {
            std::memset(nacp + Version, 0, VersionSize);
            std::memcpy(nacp + Version, version.data(), version.size());
        }
    }

    u32 Apply(ncm::ProgramId client,ncm::ProgramId id,const sf::OutBuffer &buffer,u32 actual,u8 variant) {
        if(client!=ncm::SystemAppletId::Qlaunch || !nexus_badge::Title(id.value) || variant>1 ||
            !nexus_badge::Fits(actual,buffer.GetSize(),4))return actual;
        std::unique_lock lock(g_badge_mutex,std::try_to_lock);
        if(!lock.owns_lock())return actual;

        // Consume views into the scratch buffer before reading either image.
        auto *nacp = static_cast<u8 *>(buffer.GetPointer());
        const u32 ini_size = ReadOverride(id, "config.ini", 1023);
        if (ini_size != 0) {
            ApplyMetadata(nacp, {reinterpret_cast<const char *>(g_badge_jpeg), ini_size});
        }

        const u32 custom = ReadOverride(id, variant == 0 ? "icon.jpg" : "icon174.jpg",
                                        buffer.GetSize() - nexus_badge::NacpSize);
        if (nexus_badge::Fits(actual, buffer.GetSize(), custom) &&
            nexus_badge::Jpeg(g_badge_jpeg, custom, variant == 0 ? 256u : 174u)) {
            auto *dst = nacp + nexus_badge::NacpSize;
            const auto prior = actual - nexus_badge::NacpSize;
            std::memcpy(dst, g_badge_jpeg, custom);
            if (custom < prior) {
                std::memset(dst + custom, 0, prior - custom);
            }
            return static_cast<u32>(nexus_badge::NacpSize + custom);
        }

        char path[96];
        util::SNPrintf(path,sizeof(path),"/atmosphere/usb_badges/%016llx-%u.ubg",static_cast<unsigned long long>(id.value),variant);
        FsFile file{};
        if(R_FAILED(mitm::fs::OpenSdFile(&file,path,FsOpenMode_Read)))return actual;
        ON_SCOPE_EXIT {fsFileClose(&file);};
        if(mitm::fs::HasSdFile("/atmosphere/usb_badges/disabled"))return actual;
        s64 length{};u64 got{};nexus_badge::Header h{};
        if(R_FAILED(fsFileGetSize(&file,&length)) || length<static_cast<s64>(sizeof(h)) ||
            R_FAILED(fsFileRead(&file,0,&h,sizeof(h),FsReadOption_None,&got)) || got!=sizeof(h) ||
            !nexus_badge::Valid(h,id.value,static_cast<size_t>(length)) ||
            !nexus_badge::Fits(actual,buffer.GetSize(),h.jpeg_size) || h.original_size!=actual-nexus_badge::NacpSize ||
            h.dimension!=(variant?174u:256u))return actual;
        auto* icon=static_cast<u8*>(buffer.GetPointer())+nexus_badge::NacpSize;
        u8 digest[32];crypto::GenerateSha256Hash(digest,sizeof(digest),icon,h.original_size);
        if(std::memcmp(digest,h.original_hash,32)!=0)return actual;
        if(R_FAILED(fsFileRead(&file,sizeof(h),g_badge_jpeg,h.jpeg_size,FsReadOption_None,&got)) || got!=h.jpeg_size)return actual;
        crypto::GenerateSha256Hash(digest,sizeof(digest),g_badge_jpeg,h.jpeg_size);
        if(std::memcmp(digest,h.jpeg_hash,32)!=0 || !nexus_badge::Jpeg(g_badge_jpeg,h.jpeg_size,h.dimension))return actual;
        // Mutation starts only after every read/hash/bounds check succeeded.
        std::memcpy(icon,g_badge_jpeg,h.jpeg_size);
        if(h.jpeg_size<h.original_size)std::memset(icon+h.jpeg_size,0,h.original_size-h.jpeg_size);
        return nexus_badge::NacpSize+h.jpeg_size;
    }
    struct Request {u8 source,flag,index,pad[5];u64 id;};
    static_assert(sizeof(Request)==16);
}
Result NsControlDataTraceMitmService::GetBadgeControlData(u8 source,ncm::ProgramId id,const sf::OutBuffer &buffer,sf::Out<u32> size) {
    const Request in{source,0,0,{},id.value};u32 out{};
    const auto call=handoff::Next();handoff::Record(call,id,0,0,"control-send");
    const Result rc=serviceDispatchInOut(m_forward_service.get(),0,in,out,
        .buffer_attrs={SfBufferAttr_HipcMapAlias|SfBufferAttr_Out},.buffers={{buffer.GetPointer(),buffer.GetSize()}});
    handoff::Record(call,id,0,0,"control-return",rc);R_TRY(rc);
    handoff::Record(call,id,0,0,"badge-begin");
    size.SetValue(Apply(m_client_info.program_id,id,buffer,out,0));
    handoff::Record(call,id,0,0,"badge-end");R_SUCCEED();
}
Result NsControlDataTraceMitmService::GetBadgeControlData2(u8 source,u8 flag,u8 index,ncm::ProgramId id,const sf::OutBuffer &buffer,sf::Out<u64> reply) {
    const Request in{source,flag,index,{},id.value};u64 out{};
    const auto call=handoff::Next();handoff::Record(call,id,6,0,"control-send");
    const Result rc=serviceDispatchInOut(m_forward_service.get(),6,in,out,
        .buffer_attrs={SfBufferAttr_HipcMapAlias|SfBufferAttr_Out},.buffers={{buffer.GetPointer(),buffer.GetSize()}});
    handoff::Record(call,id,6,0,"control-return",rc);R_TRY(rc);
    handoff::Record(call,id,6,0,"badge-begin");
    // Keep all native lower-word flags. Only the documented upper size changes.
    const u32 size=index==0?Apply(m_client_info.program_id,id,buffer,out>>32,flag):static_cast<u32>(out>>32);
    reply.SetValue((out&0xffffffffULL)|(static_cast<u64>(size)<<32));
    handoff::Record(call,id,6,0,"badge-end");R_SUCCEED();
}
Result NsControlDataTraceMitmService::GetBadgeControlData3(u8 source,u8 flag,ncm::ProgramId id,const sf::OutBuffer &buffer,sf::Out<BadgeControlReply> reply) {
    const Request in{source,flag,0,{},id.value};BadgeControlReply out{};
    const auto call=handoff::Next();handoff::Record(call,id,19,0,"control-send");
    const Result rc=serviceDispatchInOut(m_forward_service.get(),19,in,out,
        .buffer_attrs={SfBufferAttr_HipcMapAlias|SfBufferAttr_Out},.buffers={{buffer.GetPointer(),buffer.GetSize()}});
    handoff::Record(call,id,19,0,"control-return",rc);R_TRY(rc);
    handoff::Record(call,id,19,0,"badge-begin");
    out.size=Apply(m_client_info.program_id,id,buffer,out.size,flag);
    reply.SetValue(out);handoff::Record(call,id,19,0,"badge-end");R_SUCCEED();
}
}
