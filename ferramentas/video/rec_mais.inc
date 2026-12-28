        // Vídeos por tema. Cada grupo grava-se à parte: "./rec raw letra.ttf p" (pincéis), e (efeitos), s (Studio), x (exportar e personalizar).
        const auto page = [&](const char* n, uint32_t c) { S.close(); S.create(root + "/" + n + ".anp", 1920, 1080, 12); S.snapShapes = false; S.taper = 0.f; S.onion = false; tick(33); fit(); S.setLayer(0); S.color = c; auto a = scr({900, 500}); S.bucketAt(a[0], a[1]); S.setLayer(1); tick(400); fit(); off(); };
        const auto wave = [&](float x0, float x1, float y, float h, float k) { Way w; for (int i = 0; i <= 60; ++i) w.push_back({mix(x0, x1, i / 60.f), y + h * std::sin(i * k)}); return w; };
        const auto tapBox = [&](const ui::Box& z, int go) { if (z.w <= 0) std::printf("sem caixa\n"); glide(z.x + z.w / 2, z.y + z.h / 2, go); press = 1; feed(app::Down, fx, fy); wait(2); feed(app::Up, fx, fy); press = 0; wait(2); };
        const auto slide = [&](const ui::Box& z, float from, float to, int n) { if (z.w <= 0) std::printf("sem cursor\n"); const float y = z.y + z.h / 2; drag(z.x + z.w * from, y, z.x + z.w * to, y, n); wait(3); };
        if (only == "p") {
            page("fogo", 0xFF1A1730);
            begin("p1fogo"); wait(4); draw(wave(180, 1740, 800, 26, .3f), 0xFFFF7A2E, 130, "luz.fogo", 50); wait(14);
            draw(wave(620, 1300, 420, 40, .16f), 0xFF4FC8FF, 90, "luz.fogo-anime", 30); wait(24); end(); off();
            page("livros", 0xFFF3F4FA);
            S.tool = app::Tool::Pen;
            begin("p2livros"); wait(4); press_(ui::Btn::Brush); wait(14);
            for (int c : {2, 6, 7, 10, 11, 12, 13}) { press_(ui::Btn::Category, -1, c, 7); wait(13); }
            wait(6); end(); away(); off();
            page("mata", 0xFFF7B98A);
            begin("p3mata"); wait(3);
            draw(wave(-20, 1940, 640, 26, .2f), 0xFF8A6C9E, 170, "natureza.pinheiro", 30);
            draw(wave(-20, 1940, 800, 20, .3f), 0xFF3C5B63, 260, "natureza.pinheiro", 36);
            draw(wave(-20, 1940, 960, 14, .6f), 0xFF2F7D62, 120, "natureza.grama", 30); draw(wave(-20, 1940, 1040, 10, .6f), 0xFF25644F, 130, "natureza.grama", 24);
            draw(wave(560, 1100, 260, 30, .1f), 0xFF5B4A78, 70, "natureza.passaros", 14); wait(16); end(); off();
            page("ceu", 0xFF27346E);
            begin("p4ceu"); wait(3); dab(1440, 300, 0xFFFFF3D0, 330, kMoon, 6); wait(8);
            for (int i = 0; i < 8; ++i) { static const float q[8][2] = {{180, 160}, {420, 300}, {640, 120}, {860, 260}, {1060, 110}, {300, 520}, {1760, 160}, {1120, 420}}; dab(q[i][0], q[i][1], 0xFFFFF0BE, 60, kGlow, 2); }
            draw(wave(160, 1020, 640, 40, .12f), 0xFFE4EAFF, 170, "ceu.nuvem-macia", 26); draw(wave(980, 1800, 860, 40, .14f), 0xFFC9D6FF, 190, "ceu.nuvem-macia", 26); wait(20); end(); off();
            page("raio", 0xFF1D2148);
            begin("p5raio"); wait(3);
            draw({{560, 60}, {640, 260}, {560, 440}, {700, 660}, {640, 900}}, 0xFF7FB8FF, 24, "luz.raio-ramos", 9); wait(10);
            draw({{1300, 40}, {1200, 280}, {1340, 480}, {1220, 700}, {1330, 940}}, 0xFFC79BFF, 28, "luz.raio-ramos", 9); wait(10);
            draw({{940, 60}, {980, 300}, {900, 520}, {980, 760}}, 0xFF9FE6FF, 16, "luz.raio", 7); wait(24); end(); off();
            page("meu", 0xFFF3F4FA);
            S.brush = "tinta.pincel"; S.width = 30; S.color = 0xFF3D55B8;
            begin("p6meu"); wait(3); draw(wave(420, 1500, 240, 60, .16f), 0xFF3D55B8, 30, "tinta.pincel", 14); wait(4);
            press_(ui::Btn::Brush, -1, -1, 7); { const ui::Box z = U.boxOf(S, ui::Btn::Brush); press = 1; feed(app::Down, z.x + z.w / 2, z.y + z.h / 2); wait(1); feed(app::Up, z.x + z.w / 2, z.y + z.h / 2); press = 0; } wait(12);
            for (int s : {0, 1}) { std::printf("cursor %d: %.0f\n", s, U.boxOf(S, ui::Btn::Slider, s).w); }
            { const ui::Box z = U.boxOf(S, ui::Btn::Slider, 0); if (z.w > 0) slide(z, .3f, .75f, 14); } wait(4);
            press_(ui::Btn::Advanced); wait(16);
            for (int i : {1, 2, 3}) if (U.boxOf(S, ui::Btn::TuneTab, -1, i).w > 0) { press_(ui::Btn::TuneTab, -1, i, 7); wait(12); }
            wait(8); end(); off();
        }
        if (only == "e") {
            S.setLayer(1); S.setFrame(0); S.onion = false; tick(400); off();
            const auto effects = [&] { press_(ui::Btn::Layer, S.layer()); wait(6); press_(ui::Btn::Item, -1, 6, 8); wait(8); };
            begin("e1abre"); wait(6); effects(); wait(24); end();
            begin("e2brilho"); wait(4); press_(ui::Btn::StyleRow, -1, 4); wait(12); slide(U.boxOf(S, ui::Btn::Slider, 21), .35f, .8f, 20); wait(8); slide(U.boxOf(S, ui::Btn::Slider, 22), .3f, .7f, 14); wait(6);
            press_(ui::Btn::StyleRow, -1, 5); wait(8); { const ui::Box z = U.boxOf(S, ui::Btn::Wheel); if (z.w > 0) { drag(z.x + z.w * .5f, z.y + z.h * .2f, z.x + z.w * .8f, z.y + z.h * .5f, 16); } } wait(12); away(); wait(24); end(); off();
            S.styleLayer(1, style::Style{}); S.setLayer(1); tick(400);
            press_(ui::Btn::More); press_(ui::Btn::Item, -1, 0); off(); tick(400);
            begin("e3corte"); wait(4);
            draw({{1160, 560}, {1130, 640}, {1140, 760}, {1070, 830}, {940, 850}, {830, 850}}, 0xFF6C8FD8, 120, "", 20); wait(10);
            effects(); press_(ui::Btn::StyleRow, -1, 2); wait(30); end();
            begin("e4mistura"); wait(4); press_(ui::Btn::StyleRow, -1, 0); wait(12); press_(ui::Btn::StyleMode, -1, 2); wait(20); away(); wait(24); end(); off();
            S.setLayer(1); tick(400);
            S.showLayer(2, false); S.setLayer(1); tick(400);
            begin("e5alfa"); wait(4); effects(); press_(ui::Btn::StyleRow, -1, 1); wait(10); away(); wait(4);
            for (int i = 0; i < 4; ++i) draw({{740, 600.f + 66 * i}, {960, 622.f + 66 * i}, {1190, 600.f + 66 * i}}, i % 2 ? 0xFFFFD23F : 0xFFFF7A9A, 30, "", 9); wait(24); end(); off();
            for (int i = 0; i < 4; ++i) S.undo();
            S.showLayer(2, false); S.setLayer(1); tick(400);
            begin("e6pixel"); wait(4); effects(); slide(U.boxOf(S, ui::Btn::Slider, 20), .02f, .62f, 40); wait(14); away(); wait(8); play(50); end(); off();
            { style::Style g; g.glow = true; g.size = 40; g.color = 0xFF6CF5FF; S.styleLayer(1, g); } tick(400);
            begin("e7tudo"); wait(4); play(76); end();
        }
        if (only == "s") {
            using A = ui::suite::Act;
            ui::suite::Suite& Z = U.studio(); film::Reel& R = Z.reel();
            const auto go = [&](A a, int64_t i = 0, int n = 9) { const ui::Box z = Z.boxOf(S, a, i); if (z.w <= 0) { std::printf("Studio: sem botão %d\n", (int)a); return; } tapBox(z, n); };
            S.setFrame(0); S.onion = false; tick(400);
            constexpr int64_t K = film::kRate;
            begin("s1entra"); wait(8); press_(ui::Btn::Studio); wait(24); go(A::Play); wait(34); end(); if (R.playing()) R.play(S, false, t); off();
            for (int i = 0; i < 3; ++i) { R.chosen = R.film().lanes[0].pieces.back().id; go(A::Twice); }
            R.seek(0); tick(400); off();
            begin("s2corta"); wait(5);
            { const float y = Z.tape().y - 16; drag(1400, y, 1400 - (Z.xOf(R.needle() + K) - Z.xOf(R.needle())) * 1.5f, y, 18); wait(4); go(A::Cut); wait(14);
              const ui::Box b = Z.boxOf(S, A::Left); drag(b.x + 6, b.y + b.h / 2, b.x + 6 + 110, b.y + b.h / 2, 18); wait(12); }
            go(A::Twice); wait(20); end(); off();
            begin("s3mais"); wait(5); go(A::Add); wait(40); go(A::New, 0, 14); wait(12); end(); off();
            for (int i = 0; i < 24; ++i) { if (i) S.addFrame(); bird(i % 4, 0); }
            S.setFrame(0); tick(400); fit();
            begin("s4passaro"); play(30); end(); off();
            press_(ui::Btn::Studio); tick(400);
            const int64_t fly = R.chosen; std::printf("pássaro: pedaço %lld, %.1f s\n", (long long)fly, R.piece(fly)->length / double(K));
            begin("s5sobe"); wait(5); go(A::Lift); wait(20); end();
            R.edit(S, [&](film::Film& f) { film::Piece* p = film::pieceOf(f, fly); p->start = 0; return true; }); R.chosen = fly; R.seek(0); tick(400); off();
            begin("s6move"); wait(4); go(A::Move); wait(10);
            { const auto v = Z.view(S); const auto to = [&](float x, float y) { float a, b; v.apply(x, y, &a, &b); return std::array<float, 2>{a, b}; };
              auto a = to(400, 560), b = to(260, 700); drag(a[0], a[1], b[0], b[1], 12); wait(4);
              R.seek(R.piece(fly)->end() - 2); wait(6); auto c = to(1600, 300); drag(b[0], b[1], c[0], c[1], 24); wait(8);
              R.seek(0); wait(4); go(A::Play); wait(62); if (R.playing()) R.play(S, false, t); end(); off();
              go(A::Clear); R.seek(0); tick(400); off();
              begin("s7grava"); wait(4); go(A::Record); wait(10); b = to(400, 560); glide(b[0], b[1], 8); press = 1; feed(app::Down, fx, fy);
              for (int i = 1; i <= 56; ++i) { const float u = i / 56.f; fx = b[0] + (c[0] - b[0]) * u; fy = b[1] - 150 * std::sin(u * PI * 3) * (1 - .3f * u); feed(app::Move, fx, fy); wait(1); }
              feed(app::Up, fx, fy); press = 0; wait(16); if (R.playing()) R.play(S, false, t); R.seek(0); go(A::Play); wait(66); end(); }
        }
        if (only == "b") {  // mais pincéis: cerejeira, mar, neve, linhas, mangá, telas
            const auto row = [&](const char* b, uint32_t c, float w, float y, int n, float x0 = 120, float x1 = 1800) { exists(b); draw(wave(x0, x1, y, 16, .12f), c, w, b, n); };
            page("cerejeira", 0xFFBFE3F5);
            begin("b1flores"); wait(3);
            row("natureza.campo", 0xFF58A65C, 150, 960, 20, -20, 1940);
            draw({{1560, 960}, {1530, 760}, {1450, 560}, {1290, 420}, {1060, 330}, {800, 300}}, 0xFF5E403B, 52, "tinta.pincel", 16);
            draw({{1330, 450}, {1240, 330}, {1200, 200}}, 0xFF5E403B, 30, "tinta.pincel", 5); draw({{1480, 620}, {1600, 480}, {1700, 420}}, 0xFF5E403B, 30, "tinta.pincel", 5);
            draw({{780, 300}, {960, 290}, {1080, 340}, {1180, 380}, {1200, 210}, {1260, 330}, {1360, 460}, {1480, 600}, {1600, 480}, {1710, 420}}, 0xFFFF9EBB, 130, "natureza.sakura", 26);
            row("natureza.petalas", 0xFFFFB3C9, 110, 560, 18, 200, 1300); draw(wave(260, 760, 420, 60, .2f), 0xFFFF9A3D, 90, "natureza.borboleta", 12); wait(20); end(); off();
            page("mar", 0xFF1E6FA8);
            begin("b2mar"); wait(3);
            row("natureza.seixos", 0xFFD9C08A, 120, 1010, 16, -20, 1940); draw(wave(200, 1700, 420, 90, .12f), 0xFFFFA64D, 110, "natureza.peixes", 24); draw(wave(300, 1500, 700, 40, .15f), 0xFFFFE27A, 80, "natureza.peixes", 16);
            draw({{420, 900}, {470, 640}, {430, 380}, {480, 120}}, 0xFFCBEFFF, 100, "ceu.bolhas", 14); draw({{1480, 940}, {1440, 660}, {1500, 400}, {1460, 160}}, 0xFFCBEFFF, 80, "ceu.bolhas", 12); wait(18); end(); off();
            page("neve", 0xFF101B3D);
            begin("b3neve"); wait(3);
            draw(wave(-20, 1940, 330, 90, .1f), 0xFF4DFFB8, 260, "luz.aurora", 28); draw(wave(-20, 1940, 900, 30, .2f), 0xFF25406B, 230, "natureza.pinheiro", 20);
            row("ceu.neve", 0xFFFFFFFF, 90, 520, 16, 60, 1860); row("ceu.nevasca", 0xFFE8F2FF, 120, 760, 16, 60, 1860); wait(20); end(); off();
            page("linhas", 0xFFF3F4FA);
            begin("b4linhas"); wait(3);
            row("linha.corrente", 0xFF5B6478, 60, 130, 12); row("linha.trilho", 0xFF8A5A3C, 90, 300, 12); row("linha.ziper", 0xFF3D55B8, 70, 470, 12); row("linha.renda", 0xFFE0337A, 90, 640, 12); row("linha.bandeirinhas", 0xFFFF7A4D, 90, 800, 12); row("linha.luzes", 0xFFF2B01E, 80, 960, 12);
            wait(20); end(); off();
            page("manga", 0xFFFFFFFF);
            begin("b5manga"); wait(3);
            row("manga.hachura", 0xFF1B1F2A, 170, 170, 12, 60, 1000); row("manga.hachura-cruzada", 0xFF1B1F2A, 170, 420, 12, 60, 1000); row("manga.velocidade", 0xFF1B1F2A, 240, 760, 14, 60, 1860);
            exists("manga.impacto"); dab(1460, 320, 0xFF1B1F2A, 420, "manga.impacto", 4); wait(10); exists("manga.raiva"); dab(1080, 560, 0xFFE5383B, 120, "manga.raiva", 3); wait(20); end(); off();
            page("telas", 0xFFFBF7EE);
            begin("b6telas"); wait(3);
            row("aquarela.umido", 0xFF2F8FD8, 170, 170, 14); row("oleo.impasto", 0xFFE4572E, 150, 400, 14); row("oleo.espatula", 0xFFF2B01E, 150, 610, 14); row("pastel.oleo", 0xFF3FA37C, 120, 800, 14); row("giz.cera", 0xFF8B5CF6, 100, 960, 14); wait(22); end(); off();
        }
        if (only == "f") {  // as ferramentas sem vídeo próprio: câmara, laço, forma perfeita, harmonia, referência, som
            const auto corner = [&](float u, float v) { const pick::Frame& k = S.pickedFrame(); float x, y; k.pose.apply(mix(k.x0, k.x1, u), mix(k.y0, k.y1, v), &x, &y); return scr({x, y}); };
            const auto ring = [&](float cx, float cy, float rx, float ry, int n) { Way w; for (int i = 0; i <= n; ++i) { const float q = 2 * PI * i / n - 1.2f; w.push_back({cx + rx * std::cos(q), cy + ry * std::sin(q)}); } return w; };
            const auto path = [&](const Way& w, int n) { auto a = scr(w[0]); glide(a[0], a[1], 9); press = 1; feed(app::Down, fx, fy); for (int i = 1; i <= n; ++i) { auto q = scr(w[(w.size() - 1) * static_cast<size_t>(i) / static_cast<size_t>(n)]); fx = q[0]; fy = q[1]; feed(app::Move, fx, fy); wait(1); } feed(app::Up, fx, fy); press = 0; wait(3); };
            // câmara com keyframes: aproxima da personagem entre o primeiro frame e o último
            S.setLayer(S.layerCount() - 1); S.setFrame(0); S.onion = false; tick(400); off();
            begin("f1camara"); wait(6); press_(ui::Btn::Camera); wait(12);
            { const ui::Box z = U.moves().boxOf(Act::Ruler); drag(z.x + 14, z.y + z.h / 2, z.x + z.w * .93f, z.y + z.h / 2, 18); wait(6); S.setFrame(S.length() - 1); wait(2); }
            { auto k = scr({1920, 1080}), m = scr({1440, 810}); drag(k[0], k[1], m[0], m[1], 26); wait(5); auto p = scr({680, 420}), q = scr({680, 540}); drag(p[0], p[1], q[0], q[1], 20); wait(12); }
            std::printf("keyframes da câmara: %s\n", S.document().camera.empty() ? "não" : "sim");
            S.setFrame(0); bar(Act::Play, 0, 9); off(); wait(75); if (S.playing()) S.play(false, t); bar(Act::Done, 0, 8); wait(2); end();

            // laço: corta pelo risco, leva, estica; e a perspetiva
            page("laco", 0xFFBFE3F5); doll(Doll{kPoses[0]}, true, true); tick(400); off();
            begin("f2laco"); wait(5); press_(ui::Btn::Lasso); wait(4); path(ring(960, 455, 150, 105, 60), 26); wait(8);
            std::printf("laço: %zu\n", S.pickedCount());
            { auto a = corner(.3f, .5f); drag(a[0], a[1], a[0] + 230, a[1] - 60, 18); wait(6); auto b = corner(1, 1); drag(b[0], b[1], b[0] + 90, b[1] + 70, 16); wait(16); }
            end();
            S.unpick(); S.undo(); S.undo(); tick(400);
            begin("f3perspetiva"); wait(3); press_(ui::Btn::Picked, -1, 4); wait(8); press_(ui::Btn::Picked, -1, 6); wait(6);
            { auto a = corner(1, 0); drag(a[0], a[1], a[0] + 60, a[1] + 110, 18); wait(4); auto b = corner(1, 1); drag(b[0], b[1], b[0] + 60, b[1] - 90, 18); wait(20); }
            end(); S.unpick(); off();

            // forma perfeita: desenhar torto e segurar
            page("forma", 0xFFFDF6E8); S.snapShapes = true;
            const auto rest = [&](const Way& w, uint32_t c, int n) { S.tool = app::Tool::Pen; S.color = c; S.width = 16; S.brush = ""; auto a = scr(w[0]); glide(a[0], a[1], 7); press = 1; t += 400; S.pointer(app::Down, 1, a[0], a[1], 1.f, t); for (int i = 1; i <= n; ++i) { auto q = scr(w[(w.size() - 1) * static_cast<size_t>(i) / static_cast<size_t>(n)]); fx = q[0]; fy = q[1]; S.pointer(app::Move, 1, fx, fy, 1.f, t); wait(1); } wait(26); S.pointer(app::Up, 1, fx, fy, 1.f, t += 8); press = 0; wait(5); };
            begin("f4forma"); wait(4);
            { Way c; for (int i = 0; i <= 80; ++i) { const float q = 2 * PI * i / 80.f - 1.5f, r = 210 + 13 * std::sin(q * 3) + 8 * std::sin(q * 7); c.push_back({470 + r * std::cos(q), 480 + r * std::sin(q)}); } rest(c, 0xFFE4572E, 24); }
            { const float k[5][2] = {{860, 300}, {1300, 285}, {1315, 660}, {850, 675}, {862, 305}}; Way c; for (int s = 0; s < 4; ++s) for (int i = 0; i < 20; ++i) { const float u = i / 20.f; c.push_back({mix(k[s][0], k[s + 1][0], u) + 5 * std::sin(i * .9f), mix(k[s][1], k[s + 1][1], u) + 5 * std::cos(i * .8f)}); } c.push_back({862, 305}); rest(c, 0xFF2F8FD8, 26); }
            { Way c; for (int i = 0; i <= 50; ++i) c.push_back({mix(260, 1620, i / 50.f), 880 + 11 * std::sin(i * .5f)}); rest(c, 0xFF3FA37C, 18); }
            wait(14); end(); S.snapShapes = false; off();

            // harmonia: a cor e a que combina com ela
            page("cor", 0xFFFFFFFF);
            begin("f5harmonia"); wait(5); press_(ui::Btn::Swatch); wait(10);
            { const ui::Box z = U.boxOf(S, ui::Btn::Wheel); const float cx = z.x + z.w / 2, cy = z.y + z.h / 2, r = (z.w / 2 - 8 * U.density) * .78f; const auto on = [&](float a) { return std::array<float, 2>{cx + r * std::sin(a), cy - r * std::cos(a)}; };
              auto a = on(.3f); glide(a[0], a[1], 9); press = 1; feed(app::Down, fx, fy); for (int i = 1; i <= 34; ++i) { auto q = on(.3f + 3.4f * i / 34.f); fx = q[0]; fy = q[1]; feed(app::Move, fx, fy); wait(1); } feed(app::Up, fx, fy); press = 0; wait(12);
              const uint32_t one = S.color; auto q = on(.3f + 3.4f + PI); glide(q[0], q[1], 10); press = 1; feed(app::Down, fx, fy); wait(2); feed(app::Up, fx, fy); press = 0; wait(16); const uint32_t two = S.color; std::printf("cores %08x %08x\n", one, two); away(); wait(3);
              draw(wave(300, 1600, 400, 90, .2f), one, 90, "", 20); draw(wave(300, 1600, 700, 90, .2f), two, 90, "", 20); }
            wait(16); end(); off();

            // referência ao lado, e desenhar a olhar para ela
            page("referencia", 0xFFFFF4DC);
            std::filesystem::copy_file(out + "/referencia.png", reference::beside(S.project()->path()), std::filesystem::copy_options::overwrite_existing);
            begin("f6referencia"); wait(5); press_(ui::Btn::Reference); for (int i = 0; i < 200 && !U.reference().shown(); ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(5)); U.tick(S, t); } wait(10);
            { const ui::Box z = U.reference().box(); drag(z.x + z.w * .3f, z.y + 14, z.x + z.w * .3f - 30, z.y + 150, 16); wait(6); const Doll d{kPoses[0]}; draw(d.body(), kInk, 13, "", 20); draw(d.stem(), kInk, 11, "", 5); draw(d.leaf(1), kInk, 9, "", 7); draw(d.leaf(-1), kInk, 9, "", 7); draw(d.eye(-1), kInk, 25, "", 3); draw(d.eye(1), kInk, 25, "", 3); draw(d.mouth(), kInk, 10, "", 4); }
            wait(14); end(); off(); press_(ui::Btn::Reference);

            // som: a camada, aparar, e o tempo da animação
            struct Songs : media::Source {
                std::shared_ptr<std::vector<media::Entry>> all = std::make_shared<std::vector<media::Entry>>(); std::vector<uint8_t> song;
                bool allowed() override { return true; } void ask() override {} void browse() override {} void refresh() override {} media::List list() override { return nullptr; }
                std::shared_ptr<const media::Thumb> thumb(int64_t) override { return nullptr; } bool news() override { return false; } bool read(int64_t, std::vector<uint8_t>*) override { return false; }
                std::shared_ptr<media::Reel> video(const media::Entry&) override { return nullptr; } bool soundsAllowed() override { return true; } media::List sounds() override { return all; }
                bool readSound(int64_t, std::vector<uint8_t>* f) override { *f = song; return true; }
            } songs;
            songs.all->push_back({1, "Batida do Broto.mp3", 0, 4000}); songs.all->push_back({2, "Passarinhos.mp3", 0, 12000}); songs.all->push_back({3, "Minha voz.m4a", 0, 7000});
            { auto& f = songs.song; const uint32_t rate = 24000, n = rate * 4, bytes = n * 2; const auto put = [&](uint32_t v, int k) { for (int i = 0; i < k; ++i) f.push_back(static_cast<uint8_t>(v >> (8 * i))); }; const auto tag = [&](const char* s) { f.insert(f.end(), s, s + 4); };
              tag("RIFF"); put(36 + bytes, 4); tag("WAVE"); tag("fmt "); put(16, 4); put(1, 2); put(1, 2); put(rate, 4); put(rate * 2, 4); put(2, 2); put(16, 2); tag("data"); put(bytes, 4);
              for (uint32_t i = 0; i < n; ++i) { const float s = i / float(rate), b = std::fmod(s, .5f), c = std::fmod(s + .25f, .5f), v = std::sin(2 * PI * 110 * s) * std::exp(-b * 9) * .9f + std::sin(2 * PI * 330 * s) * std::exp(-c * 16) * .45f; put(static_cast<uint16_t>(static_cast<int16_t>(v * 30000)), 2); } }
            page("som", 0xFFBFE3F5); for (int k = 0; k < 12; ++k) { if (k) S.addFrame(); doll(Doll{kPoses[k]}, true, true); } S.setFrame(0); tick(400); for (int i = 0; i < 20; ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(20)); tick(33); } off();
            auto* const had = U.photos; U.photos = &songs;
            begin("f7som"); wait(5); press_(ui::Btn::More); wait(6); press_(ui::Btn::Item, -1, 2); wait(12); press_(ui::Btn::Song, -1, 0);
            for (int i = 0; i < 600 && (U.popup() == ui::Popup::Hearing || S.sound().working()); ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(4)); if (i % 12 == 0) wait(1); else U.tick(S, t); }
            std::printf("faixas %zu\n", S.tracks().size()); wait(14);
            const auto part = [&](ui::tracks::Part p) { return U.boxOf(S, ui::Btn::Sound, static_cast<int>(p), 0); };
            { const ui::Box z = part(ui::tracks::Part::Clip); glide(z.x + 60, z.y + z.h / 2, 9); press = 1; feed(app::Down, fx, fy); wait(2); feed(app::Up, fx, fy); press = 0; wait(12); }
            { const ui::Box z = part(ui::tracks::Part::Left); if (z.w > 0) { drag(z.x + z.w / 2, z.y + z.h / 2, z.x + z.w / 2 + 110, z.y + z.h / 2, 16); wait(10); } else std::printf("sem pega\n"); }
            press_(ui::Btn::Play, -1, -1, 9); off(); wait(50); if (S.playing()) S.play(false, t); wait(3); end(); U.photos = had;
        }
        if (only == "w") {  // textos, passagens e grupos no Studio
            using A = ui::suite::Act;
            ui::suite::Suite& Z = U.studio(); film::Reel& R = Z.reel();
            const auto go = [&](A a, int64_t i = 0, int n = 9) { const ui::Box z = Z.boxOf(S, a, i); if (z.w <= 0) { std::printf("Studio: sem botão %d\n", (int)a); return; } tapBox(z, n); };
            const auto center = [&](float x, float y) { float a, b; Z.view(S).apply(x, y, &a, &b); return std::array<float, 2>{a, b}; };
            constexpr int64_t K = film::kRate;
            S.setFrame(0); S.onion = false; tick(400);
            press_(ui::Btn::Studio); tick(400);
            const int64_t one = R.film().lanes[0].pieces[0].id;
            R.chosen = one; R.twice(S); R.seek(R.length());
            // a segunda cena: noite, com lua e montanhas
            const int64_t n = S.newAnimation(); R.add(S, n); const int64_t night = R.chosen; (void)night;
            Z.leave(S); S.openAnimation(n); tick(100); fit(); S.setLayer(0);
            S.color = 0xFF1B1F4B; { auto a = scr({900, 500}); S.bucketAt(a[0], a[1]); }
            dab(1380, 330, 0xFFFFF3D0, 420, kMoon, 0);
            draw(wave(-20, 1940, 760, 60, .2f), 0xFF343A7A, 260, "natureza.pinheiro", 0); draw(wave(-20, 1940, 950, 30, .3f), 0xFF10132F, 330, "natureza.pinheiro", 0);
            for (int i = 0; i < 7; ++i) { static const float q[7][2] = {{180, 160}, {420, 300}, {640, 120}, {860, 260}, {1060, 110}, {300, 480}, {1760, 160}}; dab(q[i][0], q[i][1], 0xFFFFF0BE, 60, kGlow, 0); }
            const int64_t b = S.newAnimation(); S.openAnimation(b); fit();
            for (int i = 0; i < 24; ++i) { if (i) S.addFrame(); bird(i % 4, 0); }
            S.setFrame(0); tick(300);
            Z.enter(S); R.chosen = 0; R.seek(0); tick(400); off();
            S.color = 0xFFFFFFFF;
            std::printf("filme %.1f s, %zu cenas\n", R.length() / double(K), R.film().lanes[0].pieces.size());
            begin("w1escreve"); wait(5); go(A::Add); wait(14); go(A::Words); wait(8);
            { const std::string word = "O Salto do Broto"; for (size_t i = 1; i <= word.size(); ++i) { U.typed(S, word.substr(0, i), i, false); wait(3); } } wait(8); U.endTyping(S); wait(26); end();
            const int64_t title = R.chosen;
            begin("w2aspeto"); wait(5); go(A::Style); wait(12); go(A::Ink, 6); wait(10); go(A::Face, 1); wait(10); go(A::Face, text::Faces::kCount); wait(16);
            { auto a = center(960, 540), b = center(960, 210); drag(a[0], a[1], b[0], b[1], 18); } wait(18); end();
            begin("w3letra"); wait(5); go(A::Face, text::Faces::kCount + 1); { const float x = fx, y = fy; for (int i = 0; i < 80 && R.playing(); ++i) wait(1); fx = x; fy = y; } wait(4); go(A::Done); wait(10); end(); off();
            R.chosen = 0; { const auto& v = R.film().lanes[0].pieces; for (size_t i = 1; i < v.size(); ++i) std::printf("corte em %.1f\n", v[i].start / double(K)); }
            const int64_t last = R.film().lanes[0].pieces.back().id; R.seek(R.piece(last)->start); tick(400); off();
            begin("w4passa"); wait(6); go(A::Joint, last); wait(14); go(A::Passage, film::Melt); wait(44); go(A::Passage, film::Push); wait(44); go(A::Passage, film::Near); wait(40);
            { const ui::Box z = Z.boxOf(S, A::Slider); drag(z.x + z.w * .42f, z.y + z.h / 2, z.x + z.w * .62f, z.y + z.h / 2, 14); } wait(56); go(A::Done); wait(8); end(); off();
            R.seek(0); R.add(S, b); R.lift(S); const int64_t fly = R.chosen;
            R.edit(S, [&](film::Film& f) { film::Piece* p = film::pieceOf(f, fly); p->start = 0; p->base.dx = 60; p->base.dy = -60; return true; });
            R.chosen = title; R.seek(K); tick(400); off();
            begin("w5grupo"); wait(5); go(A::Many); wait(12); go(A::Piece, fly); wait(12); go(A::Group); wait(20);
            { auto a = center(960, 300), c = center(1140, 430); drag(a[0], a[1], c[0], c[1], 22); wait(8); drag(c[0], c[1], a[0], a[1], 18); wait(8); }
            { const ui::Box q = Z.boxOf(S, A::Piece, title); const float x = q.x + std::min(q.w, 500.f) * .5f, y = q.y + q.h / 2; glide(x, y, 12); press = 1; feed(app::Down, fx, fy); wait(14);
              for (int i = 1; i <= 24; ++i) { fx = x + 260.f * i / 24; feed(app::Move, fx, fy); wait(1); } feed(app::Up, fx, fy); press = 0; } wait(20); end();
        }
        if (only == "x") {
            S.onion = false; S.setFrame(0); tick(400); off();
            begin("x1exporta"); wait(6); press_(ui::Btn::Menu); wait(12); press_(ui::Btn::Item, -1, 3); wait(16); press_(ui::Btn::ExportKind, -1, 1); wait(12); press_(ui::Btn::ExportKind, -1, 2); wait(14); end();
            begin("x2limpo"); wait(6); press_(ui::Btn::ExportClear); wait(26); const ui::Box g = U.boxOf(S, ui::Btn::ExportGo); glide(g.x + g.w / 2, g.y + g.h / 2, 14); wait(18); end(); off();
            // o projeto verdadeiro na página inicial, para as definições e as lições
            S.close();
            home::Home& h = desk.home(); h.layout(W, H); h.density = 2.5f; atHome = &desk;
            const auto tap = [&](home::Btn b, int i = -1, int n = 9) { tapBox(h.boxOf(b, i), n); };
            tick(100); tap(home::Btn::New); tap(home::Btn::Create); wait(6); atHome = S.isOpen() ? nullptr : &desk;
            std::printf("projeto aberto: %d\n", S.isOpen());
            if (S.isOpen()) { fit(); doll(d0, true, true); S.setLayer(0); sky(false); tick(200); desk.leave(t); atHome = &desk; for (int i = 0; i < 40; ++i) { ::usleep(50000); tick(100); } } off();
            using B = settings::Btn;
            const auto box = [&](B b, int i = 0) { return h.options().boxOf(b, i); };
            begin("x3arruma"); wait(8); tap(home::Btn::Settings); wait(14); tapBox(box(B::Side, 1), 9); wait(12); tapBox(box(B::Side, 3), 9); wait(12); tapBox(box(B::Side, 0), 9); wait(8); tapBox(box(B::Side, 2), 7); wait(12);
            slide(box(B::Opacity), .1f, .6f, 16); wait(8); end();
            begin("x4cores"); wait(4); for (int i : {1, 2, 3}) { tapBox(box(B::Tone, i), 7); wait(9); } slide(box(B::Hue), .2f, .8f, 26); wait(4); for (int i : {2, 4}) { tapBox(box(B::Accent, i), 7); wait(9); } wait(10); end(); off();
            tapBox(box(B::Back), 6); wait(6); off();
            begin("x5aprende"); wait(8); tap(home::Btn::Learn); wait(26); tap(home::Btn::Lesson, 0); atHome = nullptr; if (!S.isOpen()) { atHome = &desk; wait(10); if (S.isOpen()) atHome = nullptr; }
            wait(60); end();
        }
        if (only == "d") {  // o painel do conta-gotas
            S.setLayer(1); S.setFrame(0); S.onion = false; tick(400); off();
            begin("d1tempo"); wait(6); press_(ui::Btn::More); wait(10); press_(ui::Btn::Item, -1, 4); wait(10);
            { const ui::Box z = U.boxOf(S, ui::Btn::Slider, 0); const float u0 = std::sqrt(400.f / 2900); drag(z.x + 30 + (z.w - 60) * u0, z.y + z.h / 2, z.x + 30 + (z.w - 60) * .85f, z.y + z.h / 2, 16); wait(4); drag(z.x + 30 + (z.w - 60) * .85f, z.y + z.h / 2, z.x + 30 + (z.w - 60) * .23f, z.y + z.h / 2, 22); }
            wait(8); for (int i = 0; i < 3; ++i) press_(ui::Btn::Item, -1, 1, 5); wait(12); press_(ui::Btn::Item, -1, 2); wait(10); end(); off();
        }
