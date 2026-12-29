#include "config.hpp"
#include "assistant/aitunnel_audio.hpp"
#include "test_directory.hpp"
#include <cassert>
#include <iostream>

using namespace openstation;
using namespace openstation::aitunnel_audio;
int main() {
    AitunnelAudioPreferences p;
    auto v=Value::make_obj();
    v["key"]=Value::make_str("sk-aitunnel-test");
    v["voice"]=Value::make_str("alloy");
    v["model"]=Value::make_str("gpt-audio-mini");
    v["profile"]=Value::make_str("katyusha");
    v["promptMode"]=Value::make_str("custom");
    v["customPrompt"]=Value::make_str("custom prompt");
    p.read(v);
    assert(p.instructions("original").find("custom prompt")!=std::string::npos);
    assert(p.instructions("original").find("original")==std::string::npos);
    assert(p.instructions("original").find("Катюша")!=std::string::npos);
    assert(!p.json_value().get("key") && p.json_value().get("keySet")->as_bool());
    assert(p.json_value(true).get("key")->as_str()=="sk-aitunnel-test");
    auto bad=Value::make_obj();
    bad["key"]=Value::make_str("test\r\nAuthorization: x");
    bad["model"]=Value::make_str("gpt-realtime");
    bad["endpoint"]=Value::make_str("https://example.com");
    p.read(bad); assert(p.model=="gpt-audio-mini" && p.key=="sk-aitunnel-test");

    std::vector<int16_t> pcm{0,1,-1,32767,-32768};
    auto data=wav(pcm);
    Reply reply;
    assert(data.size()==54 && parse_wav(data,reply) && reply.rate==16000 && reply.pcm==pcm);
    auto messages=Value::make_arr(); messages.push(message("system",p.instructions("original"))); messages.push(user_message(pcm,""));
    std::atomic<bool> stop{false};
    auto req=request(p,messages,&stop);
    assert(req.url==AitunnelAudioPreferences::endpoint && req.max_redirects==0 && req.verify_tls && req.abort_req==&stop);
    assert(req.headers["Authorization"]=="Bearer sk-aitunnel-test");
    assert(req.body.find("sk-aitunnel-test")==std::string::npos);
    auto body=Value{};
    assert(json::Parser::parse(req.body,body));
    assert(body.get("model")->as_str()=="gpt-audio-mini");
    assert(body.get("modalities")->arr_val[1].as_str()=="audio");
    assert(body.get("audio")->get("voice")->as_str()=="alloy");
    auto input=body.get("messages")->arr_val[1].get("content")->arr_val[1].get("input_audio");
    // Parse using the persistent object, not a pointer into a temporary copy.
    assert(input->get("format")->as_str()=="wav");
    assert(b64::decode(input->get("data")->as_str())==data);
    HttpClientResponse h; h.ok=true; h.status_code=200;
    auto resp=Value::make_obj(); resp["choices"]=Value::make_arr();
    auto choice=Value::make_obj(); choice["message"]=Value::make_obj();
    choice["message"]["audio"]=Value::make_obj();
    choice["message"]["audio"]["data"]=Value::make_str(b64::encode(data.data(),data.size()));
    choice["message"]["audio"]["transcript"]=Value::make_str("Привет");
    resp["choices"].push(choice); h.body=resp.dump(-1);
    std::string err;
    assert(parse_reply(h,reply,err) && reply.transcript=="Привет" && reply.pcm==pcm);
    h.status_code=402; h.body="sk-aitunnel-test";
    assert(!parse_reply(h,reply,err) && err.find("баланс")!=std::string::npos && err.find("sk-aitunnel")==std::string::npos);
    data.pop_back(); assert(!parse_wav(data,reply));
    h.status_code=200; h.truncated=true; assert(!parse_reply(h,reply,err));
    assert(!valid_base64("data:audio/wav;base64,x") && !valid_base64("A==="));
    assert(wav(std::vector<int16_t>(kMaxSamples+1)).empty());
    // Config round-trip including public secrecy and independent Realtime state.
    DaemonConfig cfg;
    auto a=Value::make_obj(); a["assistant"]=Value::make_obj();
    a["assistant"]["mode"]=Value::make_str("aitunnel_audio");
    a["assistant"]["aitunnelAudio"]=p.json_value(true);
    a["assistant"]["openaiApiKey"]=Value::make_str("sk-proj-realtime");
    cfg.from_json(a);
    assert(cfg.assistant.mode=="aitunnel_audio" && is_voice_mode(cfg.assistant.mode));
    assert(active_voice(cfg.assistant)=="alloy");
    assert(cfg.assistant.aitunnel_audio.key=="sk-aitunnel-test");
    auto public_config=cfg.to_json();
    assert(!public_config.get("assistant")->get("aitunnelAudio")->get("key"));
    assert(cfg.assistant.openai_api_key=="sk-proj-realtime");
    TestDirectory temp("aitunnel");
    cfg.path=temp.path()+"/config.json";
    assert(cfg.save());
    DaemonConfig restored;
    restored.path=cfg.path;
    assert(restored.load());
    assert(restored.assistant.aitunnel_audio.key=="sk-aitunnel-test");
    assert(restored.assistant.aitunnel_audio.profile=="katyusha");
    assert(restored.assistant.aitunnel_audio.prompt_mode=="custom");
    assert(restored.assistant.openai_api_key=="sk-proj-realtime");
    auto original=Value::make_obj();
    original["promptMode"]=Value::make_str("original");
    restored.assistant.aitunnel_audio.read(original);
    assert(restored.assistant.aitunnel_audio.instructions("original text").find("original text")!=std::string::npos);
    assert(restored.assistant.aitunnel_audio.custom_prompt=="custom prompt");
    a["assistant"]["aitunnelAudio"]=Value::make_obj();
    a["assistant"]["aitunnelAudio"]["clearKey"]=Value::make_bool(true);
    cfg.from_json(a);
    assert(cfg.assistant.aitunnel_audio.key.empty());
    assert(cfg.assistant.openai_api_key=="sk-proj-realtime");
    std::cout<<"AITUNNEL protocol, WAV, profiles and isolated credentials passed\n";
}
