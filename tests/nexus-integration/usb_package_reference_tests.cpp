// SPDX-License-Identifier: GPL-2.0-or-later
#include <stratosphere/usb/usb_package_reference.hpp>
#include <cassert>
#include <vector>
#include <string>
#include <cstdio>

namespace ref = ams::usb::package_ref;
using Bytes = std::vector<std::uint8_t>;
static constexpr char Id[] = "0123456789abcdef0123456789abcdef";

void Put(Bytes &bytes, std::size_t at, std::uint64_t value, unsigned width) {
    for (unsigned i=0; i<width; ++i) bytes.at(at+i)=static_cast<std::uint8_t>(value >> (8*i));
}
Bytes Partition(bool hfs, std::string name, Bytes payload, std::size_t &data_offset) {
    const unsigned stride = hfs ? 64 : 24;
    data_offset = 16+stride+name.size()+1;
    Bytes bytes(data_offset + payload.size());
    std::memcpy(bytes.data(),hfs ? "HFS0" : "PFS0",4);
    Put(bytes,4,1,4);
    Put(bytes,8,name.size()+1,4);
    Put(bytes,24,payload.size(),8);
    std::memcpy(bytes.data()+16+stride,name.c_str(),name.size()+1);
    std::copy(payload.begin(),payload.end(),bytes.begin()+data_offset);
    return bytes;
}
int main() {
    const auto path = std::string("/registered/000000FA/")+Id+".nca";
    ref::Descriptor d{};
    assert(ref::RegisteredId(path.c_str(),d.content_id));
    assert(!ref::RegisteredId(("/other/"+std::string(Id)+".nca").c_str(),d.content_id));
    std::memcpy(d.magic,"NXPKREF1",8);
    std::strcpy(d.path,"/games/library.nsp");
    d.version=1;
    std::size_t off;
    auto pfs = Partition(false,std::string(Id)+".cnmt.nca",Bytes(4096),off);
    d.size=4096; d.package_size=pfs.size(); d.offset=off;
    auto valid = [&](const Bytes &b) {
        return ref::ValidateContainer(d,[&](std::uint64_t at,void *out,std::size_t n) {
            assert(at<=b.size() && n<=b.size()-at);
            std::memcpy(out,b.data()+at,n);
            return true;
        });
    };
    assert(ref::ValidDescriptor(d,d.content_id) && valid(pfs));
    ++d.offset; assert(!valid(pfs)); --d.offset;
    auto corrupt=pfs;
    Put(corrupt,16,UINT64_MAX,8); assert(!valid(corrupt));
    corrupt=pfs; Put(corrupt,32,52,4); assert(!valid(corrupt));
    corrupt=pfs; Put(corrupt,4,UINT32_MAX,4); assert(!valid(corrupt));
    corrupt=pfs; corrupt[40]='f'; assert(!valid(corrupt));
    corrupt=pfs; corrupt[off-1]='x'; assert(!valid(corrupt));
    for (const char *bad : {"/games/../hidden.nsp","/games/.. /hidden.nsp","/games//bad.nsp","boot:/bad.nsp",
                            "/a\\b.nsp","/a/\"dir/b.nsp","/a/real.nca","/a.bin"}) {
        assert(!ref::SafePackagePath(bad,std::strlen(bad)));
    }
    assert(ref::SafePackagePath("/games/test.NSZ",15));
    std::uint8_t wrong[16]{};
    assert(!ref::ValidDescriptor(d,wrong));
    auto secure = Partition(true,std::string(Id)+".nca",Bytes(4096),off);
    std::size_t root_header;
    auto root=Partition(true,"secure",secure,root_header);
    constexpr auto start=0x400;
    Bytes xci(start+root.size());
    std::copy(root.begin(),root.end(),xci.begin()+start);
    std::memcpy(xci.data()+0x100,"HEAD",4);
    Put(xci,0x130,start,8); Put(xci,0x138,root_header,8);
    std::strcpy(d.path,"/games/game.XCI");d.package_size=xci.size();d.offset=start+root_header+off;
    assert(valid(xci));
    corrupt=xci;Put(corrupt,start+24,secure.size()-1,8); assert(!valid(corrupt));
    corrupt=xci;corrupt[start+80]='f'; assert(!valid(corrupt));
    corrupt=xci;Put(corrupt,0x138,1,8);assert(!valid(corrupt));
    Bytes prefixed(0x1000);
    prefixed.insert(prefixed.end(),xci.begin(),xci.end());
    d.offset+=0x1000;d.package_size=prefixed.size();assert(valid(prefixed));
    std::puts("Package references verified: ordinary NSP, CNMT, XCI secure partition, bounds, media path, wrong member, and malformed headers");
}
