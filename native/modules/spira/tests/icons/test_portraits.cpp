#include "icons/portraits.h"
#include "portrait_fixture.h"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>

namespace {
using portrait_test::Fixture;
using spira::icons::Portraits;
using Frame = std::array<std::uint32_t, 1024>;

void check(Fixture& f, const char* actor) {
    Frame color{};
    Portraits art;
    auto draw = [&](const char* n) {
        return art.draw(&f.host, f.sequel, n, color.data(), 32, 32, 16, 16, 14);
    };
    assert(!draw(nullptr) && !draw("unrecognised") && f.requests == 0);
    assert(draw(actor) && color[16 * 32 + 16] == 0xff0000ffu && color[0] == 0);
    assert(color[10 * 32 + 10] == 0xffff0000u);  // blue
    assert(color[10 * 32 + 22] == 0xff00ffffu);  // yellow
    assert(color[22 * 32 + 10] == 0xff00ff00u);  // green
    assert(color[22 * 32 + 22] == 0xff0000ffu);  // red
    const auto cached = f.requests;
    color.fill(0);
    assert(draw(actor) && color[16 * 32 + 16] == 0xff0000ffu && f.requests == cached);
    // Reusing the sprite in a full-width roster frame does not reload it.
    assert(color[2 * 32 + 2] == 0);
    assert(art.draw(&f.host, f.sequel, actor, color.data(), 32, 32, 16, 16, 14,
                    nullptr, spira::icons::PortraitShape::Full));
    assert(f.requests == cached && color[2 * 32 + 2] == 0xffff0000u);
    assert(color[29 * 32 + 29] == 0xff0000ffu && color[30 * 32 + 29] == 0);
    const auto original = color;
    for (unsigned at : {0u, 80u, Fixture::header - 173, Fixture::header - 169, Fixture::header - 42}) {
        f.archive[f.body + at] ^= 1;
        Portraits bad;
        assert(!bad.draw(&f.host, f.sequel, actor, color.data(), 32, 32, 16, 16, 14));
        assert(color == original);
        const auto failed = f.requests;
        assert(!bad.draw(&f.host, f.sequel, actor, color.data(), 32, 32, 16, 16, 14));
        assert(f.requests == failed);
        f.archive[f.body + at] ^= 1;
    }
}
}  // namespace

int main() {
    Fixture x(false, "ffx_data/gamedata/ps3data/menu/cloudsavetex/nvn/face01.dds.phyre",
              2704, 256, 256);
    check(x, "Tidus");
    Portraits guests;
    Frame guest{};
    const auto prior = x.requests;
    assert(!guests.draw(&x.host, false, "Seymour", guest.data(), 32, 32, 16, 16, 14));
    assert(x.requests == prior);  // Do not read masked Rikku as Seymour.
    Fixture y(true, "ffx-2_data/gamedata/ps3data/menu/cloudsavetex/nvn/1_1.dds.phyre", 4242, 256, 256, 24064);
    check(y, "Yuna");
    Fixture r(true, "ffx-2_data/gamedata/ps3data/menu/cloudsavetex/nvn/2_11.dds.phyre",
              4260, 256, 256, 24064);
    check(r, "Rikku");
    Fixture p(true, "ffx-2_data/gamedata/ps3data/menu/cloudsavetex/nvn/3_4.dds.phyre",
              4282, 256, 256, 24064);
    check(p, "Paine");

    // Save file names and positions differ by actor. Some outfits only
    // have a portrait in the regular menu. Both must keep all four corners.
    auto costume = [](const char* who, const char* job, unsigned slot, const char* id) {
        const bool menu = slot < 4242;
        const auto path = std::string("ffx-2_data/gamedata/ps3data/menu/") +
                          (menu ? "face_data" : "cloudsavetex") + "/nvn/" + id + ".dds.phyre";
        Fixture f(true, path.c_str(), slot, 256, 256, menu ? 0 : 24064);
        Portraits art;
        Frame out{};
        assert(art.draw(&f.host, true, who, out.data(), 32, 32, 16, 16, 14,
                        job, spira::icons::PortraitShape::Full));
        assert(out[2*32+2] == 0xffff0000u && out[2*32+29] == 0xff00ffffu);
        assert(out[29*32+2] == 0xff00ff00u && out[29*32+29] == 0xff0000ffu);
    };
    costume("Yuna", "Psychic", 4249, "1_28");
    costume("Rikku", "Psychic", 4264, "2_28");
    costume("Paine", "Psychic", 4279, "3_28");
    costume("Yuna", "Festivalist", 4250, "1_29");
    costume("Rikku", "Festivalist", 4266, "2_30");
    costume("Paine", "Festivalist", 4281, "3_31");
    costume("Rikku", "Mascot", 4263, "2_26");
    costume("Paine", "Mascot", 4278, "3_27");
    costume("Rikku", "Trainer", 4218, "rikkuface_012");
    costume("Paine", "Trainer", 4201, "paineface_012");
    costume("Yuna", "Floral Fallal", 4238, "yunaface_015");
    costume("Rikku", "Machina Maw", 4221, "rikkuface_015");
    costume("Paine", "Full Throttle", 4204, "paineface_015");
    costume("Rikku", "Psychic", 4222, "rikkuface_016");
    costume("Paine", "Festivalist", 4206, "paineface_017");

    // A dressphere change reloads only the requested person. If a KO hides
    // the current job, keep their previously observed costume.
    Fixture m(true, "ffx-2_data/gamedata/ps3data/menu/cloudsavetex/nvn/1_2.dds.phyre",
              4248, 256, 256, 24064);
    Portraits art;
    Frame pixels{};
    assert(art.draw(&y.host, true, "Yuna", pixels.data(), 32, 32, 16, 16, 14, "Gunner"));
    assert(art.draw(&m.host, true, "Yuna", pixels.data(), 32, 32, 16, 16, 14, "Gun Mage"));
    const auto n = m.requests;
    assert(!art.draw(&m.host, true, "Yuna", pixels.data(), 32, 32, 16, 16, 14, "Unknown"));
    Portraits fresh;
    assert(!fresh.draw(&m.host, true, "Yuna", pixels.data(), 32, 32, 16, 16, 14, "KO"));
    assert(m.requests == n);
    assert(n > 0);
    assert(art.draw(&m.host, true, "Yuna", pixels.data(), 32, 32, 16, 16, 14, "KO"));
    assert(m.requests == n);
    assert(!art.draw(&m.host, true, "Tidus", pixels.data(), 32, 32, 16, 16, 14));
    assert(m.requests == n);
    Fixture alt(true, "ffx-2_data/gamedata/ps3data/menu/face_data/nvn/paineface_004.dds.phyre",
                4193, 256, 256);
    check(alt, "Paine");

    // A costume with a transparent upper half should sit higher in the
    // medallion. The lower corners retain their original left/right order.
    for(unsigned i=0;i<65536;i+=16)
        if(i%4096>=2048)alt.archive[alt.body+Fixture::header+i]=0;
    Portraits padded;
    Frame framed{};
    assert(padded.draw(&alt.host,true,"Paine",framed.data(),32,32,16,16,14,"Warrior"));
    assert(framed[13*32+10]==0xff00ff00u && framed[13*32+22]==0xff0000ffu);
    assert(framed[6*32+16]==0);
    for(unsigned i=0;i<65536;i+=16)
        if(i%4096>=2048)x.archive[x.body+Fixture::header+i]=0;
    Frame front{},sequel{};
    auto full=spira::icons::PortraitShape::Full;
    assert(padded.draw(&x.host,false,"Tidus",front.data(),32,32,16,16,14,nullptr,full));
    assert(padded.draw(&alt.host,true,"Paine",sequel.data(),32,32,16,16,14,"Warrior",full));
    assert(front==sequel && front[29*32+2]==0xff00ff00u && front[29*32+29]==0xff0000ffu);
}
