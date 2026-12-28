        // O que nos distingue: camada em loop, vários frames, movimento por cima do loop e câmara em tempo real. Nomes a começar por "u":
        // "./rec raw letra.ttf u" grava só estes.
        S.setLayer(S.layerCount() - 1); S.setFrame(0); S.onion = false; tick(400);
        const auto bird = [&](int k, int show) {   // 4 desenhos: a asa sobe e desce
            const float x = 400, y = 560, bob = k == 0 ? 8.f : k == 2 ? -10.f : 0.f;
            const auto s = [&](int n) { return show ? std::max(1, n * show / 10) : 0; };
            const auto oval = [&](float cx, float cy, float a, float b) { Way w; for (int i = 0; i <= 50; ++i) { const float q = 2 * PI * i / 50.f - PI * .5f; w.push_back({cx + a * std::cos(q), cy + b * std::sin(q)}); } return w; };
            draw(oval(x, y + bob, 92, 66), kInk, 12, "", s(12));
            draw({{x - 84, y + bob - 20}, {x - 150, y + bob - 44}, {x - 140, y + bob - 6}, {x - 152, y + bob + 26}, {x - 82, y + bob + 26}}, kInk, 12, "", s(5));
            draw({{x + 93, y + bob - 15}, {x + 134, y + bob + 2}, {x + 92, y + bob + 19}}, kInk, 11, "", s(4));
            draw({{x + 52, y + bob - 22}, {x + 53, y + bob - 20}}, kInk, 20, "", s(2));
            const auto pour = [&](float px_, float py_, uint32_t c) { S.color = c; auto q = scr({px_, py_}); S.bucketAt(q[0], q[1]); };
            pour(x + 74, y + bob + 10, 0xFFFF8A5B); pour(x - 122, y + bob - 8, 0xFFFF8A5B); pour(x + 102, y + bob, kLeaf);
            // a asa por cima de tudo: um traço grosso escuro e outro claro lá dentro
            const float ax = x - 4, ay = y + bob - 4, bx = x - (k % 2 ? 84.f : 50.f), by = ay + (k == 0 ? -92.f : k == 2 ? 78.f : k == 1 ? -26.f : -14.f);
            Way w; for (int i = 0; i <= 20; ++i) { const float u = i / 20.f; w.push_back({mix(ax, bx, u) + 20 * std::sin(PI * u), mix(ay, by, u)}); }
            draw(w, kInk, 82, "", s(5)); draw(w, 0xFFFFE3CF, 57, "", s(4));
        };
        const auto mid = [&](ui::Btn b, int l, int f) { const ui::Box z = U.boxOf(S, b, l, f); if (z.w <= 0) std::printf("sem caixa %d %d %d\n", (int)b, l, f); return std::array<float, 2>{z.x + z.w / 2, z.y + z.h / 2}; };
        const auto away = [&] { glide(W * .86f, H * .86f, 6); press = 1; feed(app::Down, fx, fy); wait(1); feed(app::Up, fx, fy); press = 0; wait(2); };
        const auto play = [&](int n) { S.setFrame(0); press_(ui::Btn::Play, -1, -1, 9); const float a = fx, b = fy; off(); wait(n); if (S.playing()) S.play(false, t); fx = a; fy = b; };

        begin("u1loop"); wait(4);
        press_(ui::Btn::More); wait(5); press_(ui::Btn::Item, -1, 0); wait(5);
        const int fly = S.layer(), hero = fly - 1;
        bird(0, 10);
        for (int k = 1; k < 4; ++k) { press_(ui::Btn::AddFrame, -1, -1, 5); bird(k, k == 1 ? 5 : 2); wait(3); }
        wait(8); end();
        begin("u2ligar"); wait(6);
        press_(ui::Btn::Layer, fly); wait(12); press_(ui::Btn::Time, -1, 0, 12); wait(26); away(); wait(6);
        play(78); end();

        // vários frames: segurar, arrastar, levar uma cópia para o fim
        S.setLayer(hero); S.setFrame(0); tick(400); for (int i = 0; i < 12; ++i) tick(33); off();
        begin("u3varios"); wait(6);
        { auto a = mid(ui::Btn::Frame, hero, 0), b = mid(ui::Btn::Frame, hero, 11); glide(a[0], a[1], 10); press = 1; feed(app::Down, fx, fy); wait(17);
          for (int i = 1; i <= 26; ++i) { const float u = i / 26.f, e = u * u * (3 - 2 * u); fx = mix(a[0], b[0], e); feed(app::Move, fx, fy); wait(1); } wait(4); feed(app::Up, fx, fy); press = 0; wait(12); }
        end();
        begin("u4copia"); wait(5);
        { const float cell = U.boxOf(S, ui::Btn::Frame, hero, 1).x - U.boxOf(S, ui::Btn::Frame, hero, 0).x; auto a = mid(ui::Btn::Frames, static_cast<int>(ui::frames::Part::Body), -1), b = mid(ui::Btn::Frame, hero, 11); drag(a[0], a[1], b[0] + cell * .42f, b[1], 30); wait(22); }
        std::printf("frames da camada: %zu, animação: %d\n", S.document().layers[static_cast<size_t>(hero)].frames.size(), static_cast<int>(S.length()));
        away(); play(76); end();

        // o loop atravessa o ecrã
        S.setLayer(fly); S.setFrame(0); tick(400); for (int i = 0; i < 12; ++i) tick(33); off();
        using ui::moves::Act;
        const auto bar = [&](Act a, int i, int go) { const ui::Box z = U.moves().boxOf(a, i); if (z.w <= 0) std::printf("sem barra %d\n", (int)a); glide(z.x + z.w / 2, z.y + z.h / 2, go); press = 1; feed(app::Down, fx, fy); wait(2); feed(app::Up, fx, fy); press = 0; wait(2); };
        const auto hand = [&](std::array<float, 2> a, std::array<float, 2> b, int n) { auto p = scr(a), q = scr(b); drag(p[0], p[1], q[0], q[1], n); };
        begin("u5mover"); wait(4);
        press_(ui::Btn::Layer, fly); wait(6); press_(ui::Btn::Item, -1, 5, 8); wait(8);
        hand({400, 560}, {190, 640}, 14); wait(4);
        { const ui::Box z = U.moves().boxOf(Act::Ruler); const float x0 = z.x + 14, x1 = z.x + z.w * .93f; glide(x0, z.y + z.h / 2, 6); press = 1; feed(app::Down, fx, fy); for (int i = 1; i <= 16; ++i) { fx = mix(x0, x1, i / 16.f); feed(app::Move, fx, fy); wait(1); if (S.frame() >= 23) break; } feed(app::Up, fx, fy); press = 0; wait(3); }
        std::printf("frame no fim da régua: %d\n", S.frame());
        S.setFrame(23); wait(2);
        hand({190, 640}, {1660, 330}, 22); wait(8);
        S.setFrame(0); bar(Act::Play, 0, 9); off(); wait(76); if (S.playing()) S.play(false, t); bar(Act::Done, 0, 8); wait(4); end();

        // câmara em tempo real, com dois dedos
        S.setFrame(0); tick(400); off();
        begin("u6camara"); wait(6);
        press_(ui::Btn::Camera); wait(12); bar(Act::Fade, 0, 12); wait(10);
        { const auto c = scr({960, 640}); const auto two = [&](int a, int id, float x, float y) { if (!U.touch(S, a, id, x, y, t)) S.pointer(a, id, x, y, 1.f, t); };
          float gap = 120; glide(c[0] - gap, c[1], 8); f2x = c[0] + gap; f2y = c[1]; press = 1; two(app::Down, 1, fx, fy); two(app::Down, 2, f2x, f2y);
          for (int i = 1; i <= 66; ++i) { const float u = std::min(1.f, i / 58.f), e = u * u * (3 - 2 * u); const float g = mix(120, 166, e), sway = 0; fx = c[0] - g + sway; f2x = c[0] + g + sway; two(app::Move, 1, fx, fy); two(app::Move, 2, f2x, f2y); wait(1); if (S.shoot() != app::Session::Shoot::Rolling && i > 8) break; }
          two(app::Up, 2, f2x, f2y); two(app::Up, 1, fx, fy); press = 0; f2x = -99; wait(20); }
        std::printf("keyframes da câmara gravados: %s\n", S.document().camera.empty() ? "não" : "sim");
        S.setFrame(0); bar(Act::Play, 0, 9); off(); wait(76); if (S.playing()) S.play(false, t); bar(Act::Done, 0, 8); wait(2); end();

        // o filme limpo, com tudo ligado
        if (!only.empty() && only[0] == 'u') for (int f = 0; f < 24; ++f) { Xform v; v.scale = 4.f / 3; const cover::Picture p = cover::paint(cover::sceneAt(S, f, S.through(v, f), 2560, 1440)); FILE* o = std::fopen((out + "/unicas" + std::to_string(f) + ".ppm").c_str(), "wb"); std::fprintf(o, "P6 2560 1440 255\n"); for (size_t i = 0; i < p.rgba.size(); i += 4) std::fwrite(&p.rgba[i], 1, 3, o); std::fclose(o); }
