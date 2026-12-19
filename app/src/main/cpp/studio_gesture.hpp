// Gestos de toque com vários dedos, reconhecidos em C++ (o Kotlin só reencaminha os toques): tocar com 2 dedos desfaz, com 3 dedos
// refaz, e manter os dedos pousados repete. Como no Procreate.
//
// Regras (os tempos são em milissegundos, as distâncias em píxeis):
//  - os dedos têm de pousar quase juntos: do 1.º ao último dentro de [joinMs]; um dedo que pousa mais tarde é zoom/pan, não toque;
//  - nenhum dedo se pode afastar mais do que [slop] do sítio onde pousou, senão é zoom/pan/rodar;
//  - o toque acaba quando o último dedo levanta, dentro de [tapMs] desde o primeiro: 2 dedos = desfazer, 3 = refazer;
//  - com os dedos parados mais de [holdMs] começa a repetir a cada [repeatMs] (o levantar já não faz mais nada);
//  - o 1.º dedo pode ter começado um traço: quando o 2.º pousa dentro de [joinMs] o resultado diz "cancelar o traço", para o
//    traço do primeiro dedo não ficar no desenho.
#pragma once
#include <cmath>
#include <cstdint>
#include <map>

namespace studio::gesture {

enum Action : int { None = 0, Undo = 1, Redo = 2 };

struct Config {
    float slop = 14.f;
    int64_t joinMs = 120;
    int64_t tapMs = 320;
    int64_t holdMs = 450;
    int64_t repeatMs = 90;
};

struct Result {
    Action action = None;
    bool cancelStroke = false;  // o 2.º dedo pousou a tempo: deitar fora o traço do 1.º
};

class Recognizer {
public:
    explicit Recognizer(const Config& c = Config{}) : cfg_(c) {}
    const Config& config() const { return cfg_; }

    /** Há uma sequência de dedos que ainda pode vir a ser um toque (a interface não deve começar zoom/pan por causa dela). */
    bool pending() const { return fingers_.size() >= 2 && valid_; }

    Result down(int id, float x, float y, int64_t t) {
        Result r;
        if (fingers_.empty()) startSession(t);
        else if (t - t0_ > cfg_.joinMs) valid_ = false;  // chegou tarde: é zoom/pan
        fingers_[id] = Finger{x, y};
        if (fingers_.size() > 3) valid_ = false;
        if (valid_) {
            if (static_cast<int>(fingers_.size()) > maxFingers_) maxFingers_ = static_cast<int>(fingers_.size());
            if (fingers_.size() == 2) r.cancelStroke = true;
        }
        return r;
    }

    Result move(int id, float x, float y, int64_t) {
        auto it = fingers_.find(id);
        if (it != fingers_.end() && std::hypot(x - it->second.x0, y - it->second.y0) > cfg_.slop) valid_ = false;
        return Result{};
    }

    Result up(int id, int64_t t) {
        Result r;
        if (fingers_.erase(id) == 0) return r;
        if (!fingers_.empty()) return r;
        if (valid_ && !repeated_ && (maxFingers_ == 2 || maxFingers_ == 3) && t - t0_ <= cfg_.tapMs) r.action = maxFingers_ == 2 ? Undo : Redo;
        reset();
        return r;
    }

    /** Chamar de tempos a tempos (por exemplo, a cada frame) enquanto há dedos pousados: devolve a repetição, se for a hora. */
    Result tick(int64_t t) {
        Result r;
        if (!valid_ || fingers_.empty()) return r;
        if (static_cast<int>(fingers_.size()) != maxFingers_ || (maxFingers_ != 2 && maxFingers_ != 3)) return r;
        if (t - t0_ < cfg_.holdMs) return r;
        if (!repeated_ || t - lastRepeat_ >= cfg_.repeatMs) {
            repeated_ = true;
            lastRepeat_ = t;
            r.action = maxFingers_ == 2 ? Undo : Redo;
        }
        return r;
    }

    /** Um toque do sistema foi cancelado: esquece tudo. */
    void reset() {
        fingers_.clear();
        valid_ = true;
        repeated_ = false;
        maxFingers_ = 0;
    }

private:
    struct Finger { float x0, y0; Finger(float x = 0, float y = 0) : x0(x), y0(y) {} };
    void startSession(int64_t t) {
        t0_ = t;
        valid_ = true;
        repeated_ = false;
        maxFingers_ = 1;
        lastRepeat_ = t;
    }

    Config cfg_;
    std::map<int, Finger> fingers_;
    bool valid_ = true, repeated_ = false;
    int maxFingers_ = 0;
    int64_t t0_ = 0, lastRepeat_ = 0;
};

}  // namespace studio::gesture
