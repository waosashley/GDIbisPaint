#include "Anim.hpp"
#include <algorithm>
#include <cstdio>

namespace paint {
bool readAnim(std::string_view f, AnimInfo& o) {
    auto nl = f.find('\n');
    if (nl == std::string_view::npos || nl > 60 || f.substr(0, 8) != "GDANIM1 ") return false;
    std::string head(f.substr(8, nl - 8));
    if (std::sscanf(head.c_str(), "%d %f", &o.groups, &o.seconds) != 2) return false;
    if (o.groups < 1 || o.groups > 9999 || !(o.seconds > 0 && o.seconds < 3600)) return false;
    o.body = f.substr(nl + 1);
    o.objects = int(std::count(o.body.begin(), o.body.end(), ';'));
    return o.objects > 0;
}

std::string expandAnim(AnimInfo const& a, int channel, int firstGroup) {
    std::string out, ch = std::to_string(channel);
    out.reserve(a.body.size());
    for (size_t i = 0; i < a.body.size(); i++) {
        char c = a.body[i];
        if (c != '@') { out += c; continue; }
        if (++i >= a.body.size()) return {};
        if (a.body[i] == 'C') { out += ch; continue; }
        if (a.body[i] != 'G') return {};
        int n = 0, digits = 0;
        while (++i < a.body.size() && a.body[i] >= '0' && a.body[i] <= '9' && digits < 5) { n = n * 10 + (a.body[i] - '0'); digits++; }
        if (i >= a.body.size() || a.body[i] != '@' || n < 1 || n > a.groups) return {};
        out += std::to_string(firstGroup + n - 1);
    }
    return out;
}
}
