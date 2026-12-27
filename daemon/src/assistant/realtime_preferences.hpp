#pragma once
#include "utils/json_min.hpp"
#include <algorithm>
#include <map>
#include <string>

namespace openstation {
// The endpoint never includes credentials or query parameters. TLS on 443 only.
struct RealtimePreferences {
    std::string profile, language = "auto", endpoint, gateway_key;
    bool gateway = false, reconnect = false;
    int sensitivity = 50;
    std::map<std::string,std::string> profiles{{"Катюша",
        "Говори естественно и тепло, обращайся на ты. Сначала отвечай по сути, обычно в одной-двух фразах. "
        "Подхватывай добрые шутки, учитывай контекст беседы. Дай собеседнику договорить. "
        "Если тебя перебили, следуй новой реплике. При настройке техники давай по одному понятному шагу. "
        "Подтверждай выполненное действие только после получения результата."}};

    static bool valid_model(const std::string& id) {
        return !id.empty() && id.size() <= 100 &&
            id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-") == std::string::npos;
    }
    static bool valid_endpoint(const std::string& url) {
        if (url.size() > 320 || url.compare(0,6,"wss://") != 0) return false;
        const auto slash = url.find('/',6);
        if (slash == std::string::npos || slash+1 == url.size()) return false;
        const auto host = url.substr(6,slash-6);
        const auto path = url.substr(slash);
        if (host.empty() || host.size()>253 || host.find('.') == std::string::npos ||
            host.back()=='.' || host.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-.") != std::string::npos ||
            host.find_last_of('.')+1 >= host.size() || host[host.rfind('.')+1]<'a' ||
            host=="localhost" || host=="api.openai.com" || path.find("..")!=std::string::npos ||
            path.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789/_.-")!=std::string::npos)
            return false;
        for (size_t i=0; i<host.size();) {
            auto j=host.find('.',i);
            if (j==std::string::npos) j=host.size();
            if (j==i || j-i>63 || host[i]=='-' || host[j-1]=='-') return false;
            i=j+1;
        }
        return true;
    }
    std::string host() const { return valid_endpoint(endpoint) ? endpoint.substr(6,endpoint.find('/',6)-6) : ""; }
    std::string path() const { return valid_endpoint(endpoint) ? endpoint.substr(endpoint.find('/',6)) : ""; }
    std::string instructions() const {
        auto it=profiles.find(profile);
        return (it==profiles.end() ? std::string() : it->second) +
            (language=="ru" ? "\nОтвечай по-русски." : language=="en" ? "\nAnswer in English." : "");
    }
    void read(const json::Value& v) {
        auto str=[&](const char* k, std::string& s) { if(auto x=v.get(k); x && x->is_str()) s=x->as_str(); };
        auto flag=[&](const char* k, bool& b) { if(auto x=v.get(k); x && x->is_bool()) b=x->as_bool(); };
        flag("gateway",gateway);
        flag("reconnect",reconnect);
        str("language",language);
        if (language!="en" && language!="ru") language="auto";
        if(auto x=v.get("sensitivity"); x && x->is_num()) sensitivity=std::clamp(x->as_int(),1,99);
        auto old=endpoint;
        str("endpoint",endpoint);
        if (!valid_endpoint(endpoint)) endpoint.clear();
        // A stored credential can only be used with the exact URL it was saved for.
        if (endpoint!=old || endpoint.empty()) gateway_key.clear();
        if (auto x=v.get("clearKey"); x && x->as_bool()) gateway_key.clear();
        if (auto x=v.get("key"); x && x->is_str() && !endpoint.empty() && !x->as_str().empty()) {
            auto key=x->as_str();
            if (key.size()<=256 && std::all_of(key.begin(),key.end(),[](unsigned char c){return c>=33 && c<=126;}))
                gateway_key=key;
        }
        if (auto x=v.get("profiles"); x && x->is_obj()) {
            auto next=RealtimePreferences().profiles;
            for (const auto& kv:x->obj_val) {
                if (kv.first.empty() || kv.first.size()>80 || !kv.second.is_str() ||
                    kv.second.as_str().size()>4096 || (next.size()>=8 && !next.count(kv.first))) continue;
                next[kv.first]=kv.second.as_str();
            }
            profiles=std::move(next);
        }
        str("profile",profile);
        if (!profiles.count(profile)) profile.clear();
    }
    json::Value json_value(bool private_config=false) const {
        using json::Value;
        auto out=Value::make_obj();
        out["profile"]=Value::make_str(profile);
        out["profiles"]=Value::make_obj();
        for (const auto& kv:profiles) out["profiles"][kv.first]=Value::make_str(kv.second);
        out["language"]=Value::make_str(language);
        out["sensitivity"]=Value::make_int(sensitivity);
        out["reconnect"]=Value::make_bool(reconnect);
        out["gateway"]=Value::make_bool(gateway);
        out["endpoint"]=Value::make_str(endpoint);
        out["keySet"]=Value::make_bool(!gateway_key.empty());
        if (private_config) out["key"]=Value::make_str(gateway_key);
        return out;
    }
};
}
