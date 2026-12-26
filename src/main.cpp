// VersionStore command line: a small "application settings" product.
#include <iostream>
#include <sstream>
#include "tree_store.hpp"

int main() {
    TreeStore store;
    std::cout << "Commands:\n"
                 "  put <version> <key> <number>   make a new version from <version>\n"
                 "  get <version> <key>\n"
                 "  list                           retained versions\n"
                 "  release <version>\n"
                 "  quit\n";
    std::string line;
    while (std::cout << "> " && std::getline(std::cin, line)) {
        std::istringstream in(line);
        std::string cmd, key;
        int v = 0, value = 0;
        in >> cmd;
        try {
            if (cmd == "put" && in >> v >> key >> value) {
                std::cout << "created version " << store.put(v, key, value) << "\n";
            } else if (cmd == "get" && in >> v >> key) {
                auto r = store.get(v, key);
                if (r) std::cout << *r << "\n"; else std::cout << "(missing key)\n";
            } else if (cmd == "list") {
                for (int x : store.versions()) std::cout << x << " ";
                std::cout << "\n";
            } else if (cmd == "release" && in >> v) {
                store.release(v);
                std::cout << "released\n";
            } else if (cmd == "quit") {
                break;
            } else {
                std::cout << "bad command\n";
            }
        } catch (const std::out_of_range& e) {
            std::cout << "error: " << e.what() << "\n";
        }
    }
}
