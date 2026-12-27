// Host test for src/shape.h: the INI value, whose bodies, where the field is zero, no folds in range, the normals, and
// with archives given (test_shape <pl1010.arc>...) each game body reshaped inside its archive.
#include <cassert>
#include <cstdio>
#include <fstream>
#include "../src/shape.h"
using Bytes = std::vector<uint8_t>;
int main(int argc, char **argv) {
    figure::Figure f;
    assert(figure::parse("110,95,105", f) && figure::format(f) == "110,95,105" && !figure::parse("300,100,100", f) && !figure::parse("", f) && !figure::parse("110,95,105,120", f));
    assert(figure::parse("110,95,105,120,90", f) && figure::format(f) == "110,95,105,120,90");
    int women = 0;
    for (const char *c : kRevCostumes)
        women += figure::shapeable(c);
    assert(women == 9 && figure::shapeable("1010") && figure::shapeable("1330") && figure::shapeable("10a0") && !figure::shapeable("1000") && !figure::shapeable("") && !figure::shapeable("original"));
    const figure::Figure big{180, 200, 200, 160, 160}, small{50, 50, 50, 50, 50};
    for (const figure::Figure &g : {big, small}) // neck, shoulder, wrist and foot stay
        for (figure::Vec3 p : {figure::Vec3{0, 141, -2}, {15, 140, 0}, {-60, 140, -1.7}, {8, 5, 3}}) {
            const figure::Vec3 q = figure::moved(p, g);
            assert(std::fabs(q.x - p.x) + std::fabs(q.y - p.y) + std::fabs(q.z - p.z) < 0.05);
        }
    for (double bust : {figure::kBustLow, figure::kBustUsual, figure::kBustHigh}) { // no folds: a volume keeps its side
        assert(figure::moved({6, bust, 13}, big, bust).z > 17.5 && figure::moved({6, bust, 13}, small, bust).z < 11.5);
        for (const figure::Figure &g : {big, small, figure::Figure{180, 100, 100}, figure::Figure{100, 100, 200}, figure::Figure{100, 100, 100, 160, 50}, figure::Figure{100, 100, 100, 50, 160}})
            for (double y = 10; y < 146; y += 1)
                for (double x = -16; x <= 16; x += 1)
                    for (double z = -15; z <= 17; z += 1) {
                        const double e = 0.01;
                        const figure::Vec3 o = figure::moved({x, y, z}, g, bust), i = figure::moved({x + e, y, z}, g, bust), j = figure::moved({x, y + e, z}, g, bust), k = figure::moved({x, y, z + e}, g, bust);
                        const double a[3] = {i.x - o.x, i.y - o.y, i.z - o.z}, b[3] = {j.x - o.x, j.y - o.y, j.z - o.z}, c[3] = {k.x - o.x, k.y - o.y, k.z - o.z};
                        const double det = a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) + a[2] * (b[0] * c[1] - b[1] * c[0]);
                        assert(det > 0 || (printf("fold: %s at %g %g %g, bust %g\n", figure::format(g).c_str(), x, y, z, bust), false));
                    }
    }
    { // a normal stays square to the moved surface, its tangent in it
        const auto grow = [](const figure::Vec3 &p) { return figure::Vec3{p.x, p.y, p.z + 0.5 * p.y}; };
        double n[3] = {0, 0, 1}, t[3] = {0, 1, 0};
        assert(figure::turned({0, 0, 0}, grow, n, t) && std::fabs(n[1] + 0.4472) < 1e-3 && std::fabs(n[2] - 0.8944) < 1e-3 && std::fabs(t[1] - 0.8944) < 1e-3 && std::fabs(t[2] - 0.4472) < 1e-3);
        double same[3] = {0, 0, 1}, along[3] = {0, 1, 0};
        assert(!figure::turned({0, 0, 0}, [](const figure::Vec3 &p) { return p; }, same, along));
    }
    Bytes broken(0x200, 0); // offsets that wrap a 32-bit size: refused, not followed
    memcpy(broken.data(), "MOD", 4);
    figure::wr<uint16_t>(broken, 4, 0xd2), figure::wr<uint16_t>(broken, 6, 1), figure::wr<uint16_t>(broken, 8, 1);
    figure::wr<uint32_t>(broken, 0x24, 0xffffff00u), figure::wr<uint32_t>(broken, 0x30, 0x80);
    assert(!figure::shape(broken, big) && figure::shaped_archive(broken, big).empty() && figure::shaped_archive({}, big).empty());
    for (int i = 1; i < argc; i++) {
        std::ifstream in(argv[i], std::ios::binary);
        const Bytes arc(std::istreambuf_iterator<char>(in), {});
        const auto was = arc_entries(arc.data(), arc.size());
        const ArcEntry *body = arc_main_model(was);
        assert(body);
        for (const figure::Figure &g : {figure::Figure(), big, small}) {
            const Bytes made = figure::shaped_archive(arc, g);
            const auto now = arc_entries(made.data(), made.size());
            assert(now.size() == was.size());
            for (size_t k = 0; k < was.size(); k++) { // the same entries in the same order, the body alone changed
                Bytes a, b;
                assert(now[k].path == was[k].path && now[k].type == was[k].type && now[k].sizeField == was[k].sizeField);
                if (&was[k] != body) {
                    assert(now[k].packed == was[k].packed && !memcmp(made.data() + now[k].offset, arc.data() + was[k].offset, was[k].packed));
                    continue;
                }
                assert(zlib_inflate(arc.data() + was[k].offset, was[k].packed, was[k].size, a) && zlib_inflate(made.data() + now[k].offset, now[k].packed, now[k].size, b));
                assert(a.size() == b.size() && (a == b) == g.plain() && figure::model_vertices(b).size() == figure::model_vertices(a).size());
                const figure::VertexBlock v = figure::vertex_block(a); // nothing but the vertices: a loaded model takes the shape
                assert(v.bytes && v.at + v.bytes == figure::rd<uint32_t>(a, 0x38) && !memcmp(a.data(), b.data(), v.at) && !memcmp(&a[v.at + v.bytes], &b[v.at + v.bytes], a.size() - v.at - v.bytes));
            }
        }
    }
    printf("shape: ok (%d archives)\n", argc - 1);
}
