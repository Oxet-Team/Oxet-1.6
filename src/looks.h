// The complete looks that come with Oxet. A look is a list of settings and nothing else, so everything can still be changed after.
#pragma once
#include <string>
#include <vector>

namespace looks {
struct Value { const char *setting; float number; };
struct Look {
    const char *key, *name;                // what you type, and what the button says
    const char *about;
    std::vector<Value> values;             // every setting of the look that is not in here goes to normal
};
const std::vector<Look> &All();
const Look *Find(const std::string &name); // by its key or its name, big and small letters are the same
// Not everything is part of a look. Ray tracing, your body, the FPS display and the colours of smoke and flashes stay as you have them.
bool Belongs(const std::string &setting);
}
