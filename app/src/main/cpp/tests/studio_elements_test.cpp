// g++ -std=c++17 -O2 -Wall studio_elements_test.cpp -o elements_test && ./elements_test
#include <cassert>
#include <cmath>
#include <cstdio>
#include "studio_elements.hpp"

using namespace studio::elements;

static StrokeView line(int64_t id, std::initializer_list<Point> pts, float width=4.f) {
    return StrokeView{id, std::vector<Point>(pts), width};
}

int main() {
    // Vários traços ligados pelas articulações formam um único elemento.
    {
        std::vector<StrokeView> s{
            line(1, {{0,0},{0,30}}), line(2, {{0,30},{-12,45}}),
            line(3, {{0,30},{12,45}}), line(4, {{0,0},{0,-18}})
        };
        auto r = selectAt(s, {0,15});
        assert(r.found && !r.ambiguous);
        assert(r.strokeIds.size()==4 && r.elementKey==1);
        assert(r.confidence > 0.5f);
    }

    // Dois personagens separados na mesma camada: seleciona só o grupo tocado.
    {
        std::vector<StrokeView> s{
            line(10, {{0,0},{0,30}}), line(11, {{0,30},{-10,45}}),
            line(20, {{120,0},{120,30}}), line(21, {{120,30},{110,45}})
        };
        auto a=selectAt(s,{0,15});
        auto b=selectAt(s,{120,15});
        assert(a.found && b.found && !a.ambiguous && !b.ambiguous);
        assert((a.strokeIds==std::vector<int64_t>{10,11}));
        assert((b.strokeIds==std::vector<int64_t>{20,21}));
    }

    // Personagens muito próximos não são fundidos apenas por proximidade.
    {
        std::vector<StrokeView> s{
            line(1, {{0,0},{0,30}}), line(2, {{0,30},{-10,45}}),
            line(3, {{9,0},{9,30}}), line(4, {{9,30},{19,45}})
        };
        auto r=selectAt(s,{4.5f,15},Config{24.f,1.f,3.f});
        assert(r.found);
        assert(r.strokeIds.size()==2);
        assert(r.ambiguous); // proximidade do segundo personagem exige confirmação
        assert(r.confidence<=0.49f);
    }

    // Uma pequena separação física não é convertida em pertença só por causa da espessura do pincel.
    {
        std::vector<StrokeView> s{
            line(40, {{0,0},{0,30}}, 12.f),
            line(41, {{0,33},{0,50}}, 12.f)
        };
        auto r=selectAt(s,{0,15},Config{24.f,1.f,3.f});
        assert(r.found && r.strokeIds.size()==1);
    }

    // No rigging, pontas grossas que se sobrepõem visualmente são reconhecidas
    // como um só elemento, mesmo com uma pequena folga entre as centerlines.
    {
        std::vector<StrokeView> s{
            line(50, {{0,0},{0,50}}, 40.f),
            line(51, {{10,0},{10,-50}}, 40.f)
        };
        Config rigConfig{24.f, 1.f, 3.f, 0.4f};
        auto r = selectAt(s, {0,20}, rigConfig);
        assert(r.found && !r.ambiguous);
        assert((r.strokeIds == std::vector<int64_t>{50,51}));
    }

    // Traços finos de personagens vizinhos continuam separados no modo rigging.
    {
        std::vector<StrokeView> s{
            line(60, {{0,0},{0,40}}, 4.f),
            line(61, {{9,0},{9,40}}, 4.f)
        };
        Config rigConfig{24.f, 1.f, 3.f, 0.4f};
        auto r = selectAt(s, {0,20}, rigConfig);
        assert(r.found && !r.ambiguous && r.strokeIds.size() == 1);
    }

    // Cruzamento no interior de dois traços não cria uma ligação implícita.
    {
        std::vector<StrokeView> s{
            line(1, {{-20,0},{20,0}}), line(2, {{0,-20},{0,20}})
        };
        auto r=selectAt(s,{0,0},Config{24.f,1.f,3.f});
        assert(r.found && r.ambiguous);
        assert(r.strokeIds.size()==1);
    }

    // Correção explícita remove um traço atribuído a outro elemento.
    {
        std::vector<StrokeView> s{
            line(1, {{0,0},{0,20}}), line(2, {{0,20},{0,40}})
        };
        OwnershipMap own;
        assert(own.assign(2, 99));
        auto r=selectAt(s,{0,10},Config{},&own);
        assert(r.found && r.strokeIds.size()==1 && r.strokeIds[0]==1);
        assert(own.ownerOf(2,1)==99);
        assert(own.assign(1,0));
        r=selectAt(s,{0,10},Config{},&own);
        assert(!r.found);
    }

    // IDs duplicados, coordenadas inválidas e toque longe não podem selecionar silenciosamente.
    {
        std::vector<StrokeView> duplicate{line(1,{{0,0},{1,1}}),line(1,{{2,2},{3,3}})};
        assert(!selectAt(duplicate,{0,0}).found);
        std::vector<StrokeView> invalid{line(1,{{NAN,0},{1,1}})};
        assert(!selectAt(invalid,{0,0}).found);
        std::vector<StrokeView> normal{line(1,{{0,0},{1,1}})};
        assert(!selectAt(normal,{200,200}).found);
    }

    std::puts("Smart Element Selection: tudo certo");
    return 0;
}
