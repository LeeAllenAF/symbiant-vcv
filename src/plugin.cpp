#include "plugin.hpp"

rack::plugin::Plugin* pluginInstance;

void init(rack::plugin::Plugin* p)
{
    pluginInstance = p;
    p->addModel(modelVagary);
#ifdef EL13 // not published yet: see the Makefile
    p->addModel(modelEl13);
#endif
}
