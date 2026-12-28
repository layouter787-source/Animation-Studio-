        // O que nos distingue: camada em loop, vários frames, movimento por cima do loop e câmara em tempo real. Nomes a começar por "u":
        // "./rec raw letra.ttf u" grava só estes.
        S.setLayer(S.layerCount() - 1); S.setFrame(0); S.onion = false; tick(400);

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
