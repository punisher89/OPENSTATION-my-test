#pragma once
#include "utils/json_min.hpp"
#include "utils/base64.hpp"
#include "net/http_client.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace openstation {
// Independent credentials and prompt policy. Never serialize the key to status.
struct AitunnelAudioPreferences {
    std::string key, model = "gpt-audio", voice = "coral";
    std::string profile = "original", prompt_mode = "original", custom_prompt;
    static constexpr const char* endpoint = "https://api.aitunnel.ru/v1/chat/completions";
    static constexpr const char* katyusha =
        "Ты Катюша. Говори по-русски естественно и тепло, обращайся на ты. "
        "Сначала отвечай по сути, обычно в одной-двух фразах. Подхватывай добрые шутки, "
        "учитывай беседу. При настройке техники давай по одному понятному шагу.";
    static bool valid_key(const std::string& k) {
        return !k.empty() && k.size() <= 256 && std::all_of(k.begin(), k.end(), [](unsigned char c){return c >= 33 && c <= 126;});
    }
    static bool valid_voice(const std::string& v) {
        return !v.empty() && v.size() <= 64 && v.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == std::string::npos;
    }
    static bool valid_model(const std::string& m) { return m == "gpt-audio" || m == "gpt-audio-mini"; }
    void read(const json::Value& v) {
        if (auto x=v.get("model"); x && x->is_str() && valid_model(x->as_str())) model=x->as_str();
        if (auto x=v.get("voice"); x && x->is_str() && valid_voice(x->as_str())) voice=x->as_str();
        if (auto x=v.get("profile"); x && x->is_str() && (x->as_str()=="original" || x->as_str()=="katyusha")) profile=x->as_str();
        if (auto x=v.get("promptMode"); x && x->is_str() && (x->as_str()=="original" || x->as_str()=="custom")) prompt_mode=x->as_str();
        if (auto x=v.get("customPrompt"); x && x->is_str() && x->as_str().size()<=4096) custom_prompt=x->as_str();
        if (auto x=v.get("key"); x && x->is_str() && valid_key(x->as_str())) key=x->as_str();
        if (auto x=v.get("clearKey"); x && x->as_bool(false)) key.clear();
    }
    json::Value json_value(bool private_config=false) const {
        using json::Value;
        auto v=Value::make_obj();
        v["endpoint"]=Value::make_str(endpoint);
        v["model"]=Value::make_str(model); v["voice"]=Value::make_str(voice);
        v["profile"]=Value::make_str(profile); v["promptMode"]=Value::make_str(prompt_mode);
        v["customPrompt"]=Value::make_str(custom_prompt);
        v["keySet"]=Value::make_bool(!key.empty());
        if (private_config) v["key"]=Value::make_str(key);
        return v;
    }
    std::string instructions(const std::string& original) const {
        std::string s = prompt_mode=="custom" && !custom_prompt.empty() ? custom_prompt : original;
        if (profile=="katyusha") s += std::string("\n") + katyusha;
        // This first HTTP audio mode exposes no station tool calls. Do not promise actions.
        s += "\nВ этом режиме отвечай голосом. Инструменты управления устройствами не подключены. "
             "Не утверждай, что выполнила действие, которого не выполняла.";
        return s;
    }
    bool operator!=(const AitunnelAudioPreferences& o) const {
        return key!=o.key || model!=o.model || voice!=o.voice || profile!=o.profile ||
               prompt_mode!=o.prompt_mode || custom_prompt!=o.custom_prompt;
    }
};

namespace aitunnel_audio {
using json::Value;
constexpr size_t kMaxSamples = 16000 * 15;
constexpr size_t kMaxResponse = 6 * 1024 * 1024;
inline void le16(std::vector<uint8_t>& b, uint16_t x) { b.push_back(x&255); b.push_back(x>>8); }
inline void le32(std::vector<uint8_t>& b, uint32_t x) { le16(b,x&65535); le16(b,x>>16); }
inline void tag(std::vector<uint8_t>& b, const char* s) { b.insert(b.end(),s,s+4); }
inline std::vector<uint8_t> wav(const std::vector<int16_t>& pcm) {
    if (pcm.empty() || pcm.size()>kMaxSamples) return {};
    std::vector<uint8_t> b; b.reserve(44+pcm.size()*2);
    tag(b,"RIFF"); le32(b,36+pcm.size()*2); tag(b,"WAVE");
    tag(b,"fmt "); le32(b,16); le16(b,1); le16(b,1); le32(b,16000);
    le32(b,32000); le16(b,2); le16(b,16);
    tag(b,"data"); le32(b,pcm.size()*2);
    for (auto s:pcm) le16(b,static_cast<uint16_t>(s));
    return b;
}
inline Value message(const char* role, const std::string& content) {
    auto v=Value::make_obj(); v["role"]=Value::make_str(role); v["content"]=Value::make_str(content); return v;
}
inline Value user_message(const std::vector<int16_t>& pcm, const std::string& text) {
    if (pcm.empty()) return message("user",text);
    auto bytes=wav(pcm);
    if(bytes.empty()) return Value{};
    auto v=message("user","");
    auto c=Value::make_arr(); auto hint=Value::make_obj();
    hint["type"]=Value::make_str("text"); hint["text"]=Value::make_str("Ответь на голосовую реплику пользователя.");
    c.push(std::move(hint));
    auto a=Value::make_obj(); a["type"]=Value::make_str("input_audio");
    a["input_audio"]=Value::make_obj();
    a["input_audio"]["data"]=Value::make_str(b64::encode(bytes.data(),bytes.size()));
    a["input_audio"]["format"]=Value::make_str("wav");
    c.push(std::move(a)); v["content"]=std::move(c); return v;
}
inline HttpClientRequest request(const AitunnelAudioPreferences& p, const Value& messages,
                                 const std::atomic<bool>* abort) {
    HttpClientRequest r;
    r.method="POST"; r.url=AitunnelAudioPreferences::endpoint;
    r.headers["Authorization"]="Bearer "+p.key; r.headers["Content-Type"]="application/json";
    r.verify_tls=true; r.max_redirects=0; r.timeout_ms=45000; r.max_body_bytes=kMaxResponse; r.abort_req=abort;
    auto b=Value::make_obj(); b["model"]=Value::make_str(p.model); b["messages"]=messages;
    b["stream"]=Value::make_bool(false); b["modalities"]=Value::make_arr();
    b["modalities"].push(Value::make_str("text")); b["modalities"].push(Value::make_str("audio"));
    b["audio"]=Value::make_obj(); b["audio"]["voice"]=Value::make_str(p.voice); b["audio"]["format"]=Value::make_str("wav");
    b["max_completion_tokens"]=Value::make_int(1024);
    r.body=b.dump(-1); return r;
}
struct Reply { std::vector<int16_t> pcm; int rate=0; std::string transcript; };
inline uint16_t u16(const std::vector<uint8_t>& b, size_t p) { return uint16_t(b[p]) | (uint16_t(b[p+1])<<8); }
inline uint32_t u32(const std::vector<uint8_t>& b, size_t p) { return uint32_t(u16(b,p)) | (uint32_t(u16(b,p+2))<<16); }
inline bool parse_wav(const std::vector<uint8_t>& b, Reply& r) {
    if (b.size()<44 || std::memcmp(b.data(),"RIFF",4) || std::memcmp(b.data()+8,"WAVE",4)) return false;
    const size_t limit = size_t(u32(b,4))+8;
    if(limit>b.size() || limit<44) return false;
    size_t off=12,data=0,bytes=0; int channels=0, rate=0;
    while(off+8<=limit) {
        const size_t n=u32(b,off+4),start=off+8;
        if(n>limit-start) return false;
        if(!std::memcmp(b.data()+off,"fmt ",4)) {
            if(n<16 || u16(b,start)!=1 || u16(b,start+14)!=16) return false;
            channels=u16(b,start+2); rate=int(u32(b,start+4));
            if((channels!=1 && channels!=2) || rate<8000 || rate>48000 || u16(b,start+12)!=channels*2) return false;
        } else if(!std::memcmp(b.data()+off,"data",4)) { data=start; bytes=n; }
        off=start+n+(n&1);
    }
    if(!channels || !rate || !data || !bytes || bytes%(channels*2) || bytes/(channels*2)>size_t(rate)*60) return false;
    r.rate=rate; r.pcm.clear(); r.pcm.reserve(bytes/(channels*2));
    for(size_t i=data;i<data+bytes;i+=channels*2) {
        int32_t x=int16_t(u16(b,i));
        if(channels==2) x=(x+int16_t(u16(b,i+2)))/2;
        r.pcm.push_back(int16_t(x));
    }
    return true;
}
inline bool valid_base64(const std::string& s) {
    if(s.empty() || s.size()>kMaxResponse || s.size()%4) return false;
    const auto at=s.find('=');
    const auto len=at==std::string::npos?s.size():at;
    if(s.size()-len>2) return false;
    for(size_t i=0;i<len;++i) {
        unsigned char c=s[i];
        if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='+'||c=='/')) return false;
    }
    return std::all_of(s.begin()+len,s.end(),[](char c){return c=='=';});
}
inline bool parse_reply(const HttpClientResponse& h, Reply& r, std::string& error) {
    r={}; error.clear();
    if(h.status_code==401 || h.status_code==403) error="Проверьте API-ключ и доступ к модели AITUNNEL.";
    else if(h.status_code==402) error="Недостаточно средств на балансе AITUNNEL.";
    else if(h.status_code==429) error="Достигнут лимит запросов AITUNNEL.";
    else if(h.status_code==400 || h.status_code==404) error="AITUNNEL отклонил параметры. Проверьте модель и голос.";
    else if(!h.ok || h.status_code!=200 || h.truncated) error="AITUNNEL недоступен или аудиоответ слишком длинный.";
    else {
        Value v;
        if(json::Parser::parse(h.body,v)) {
            const auto* c=v.get("choices");
            if(c && c->is_arr() && !c->arr_val.empty()) {
                const auto* m=c->arr_val[0].get("message");
                const auto* a=m?m->get("audio"):nullptr;
                if(a && a->is_obj()) {
                    auto d=a->get("data");
                    if(d && d->is_str() && valid_base64(d->str_val) && parse_wav(b64::decode(d->str_val),r)) {
                        if(auto t=a->get("transcript");t && t->is_str() && t->str_val.size()<=16384) r.transcript=t->str_val;
                        return true;
                    }
                }
            }
        }
        error="AITUNNEL не вернул корректный PCM16 WAV.";
    }
    return false;
}
} // namespace aitunnel_audio
} // namespace openstation
