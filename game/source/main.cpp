/*
* You'll never see anyone code like this anywhere else
* and I don't really love comments, so... good luck
*/

#include <godot_cpp/classes/engine.hpp>

import misc.pos;
import misc.string;
import misc.number;
import game.core;
import game.host.client;
import game.host.server;
import game.host.client.player;
import game.util.logging;
import game.util.threading;
import game.host.client.rendering.environment;

using namespace godot;
using namespace craftbuild;

auto initialize_module(ModuleInitializationLevel p_level) -> void {
    if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) return;

    log<LogType::VERBOSE>("Hello from the DLL!");
    log<LogType::VERBOSE>("Game version: {}"f(FULL_VERSION));

    ClassDB::register_class<Client>();
    ClassDB::register_class<Player>();
    ClassDB::register_class<SunForm>();
    ClassDB::register_class<CraftSky>();
}

auto initialize_server(ModuleInitializationLevel p_level) -> void {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) return;

	log<LogType::VERBOSE>("Hello from the Server DLL!");
    log<LogType::VERBOSE>("Game version: {}"f(FULL_VERSION));
    
	ClassDB::register_class<Server>();
}

auto uninitialize_module(ModuleInitializationLevel p_level) -> void {
    if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) return;
}

auto uninitialize_server(ModuleInitializationLevel p_level) -> void {
    if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) return;
}

extern "C" {
    auto GDE_EXPORT craftbuild_init(GDExtensionInterfaceGetProcAddress p_get_proc_address, const GDExtensionClassLibraryPtr p_library, GDExtensionInitialization* r_initialization) -> GDExtensionBool {
        thread_registry::register_thread("Main");

        auto init_obj = GDExtensionBinding::InitObject(p_get_proc_address, p_library, r_initialization);

        init_obj.register_initializer(initialize_module);
        init_obj.register_terminator(uninitialize_module);
        init_obj.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);

        return init_obj.init();
    }
    auto GDE_EXPORT craftbuild_server(GDExtensionInterfaceGetProcAddress p_get_proc_address, const GDExtensionClassLibraryPtr p_library, GDExtensionInitialization* r_initialization) -> GDExtensionBool {
        thread_registry::register_thread("Main");

        auto init_obj = GDExtensionBinding::InitObject(p_get_proc_address, p_library, r_initialization);

        init_obj.register_initializer(initialize_server);
        init_obj.register_terminator(uninitialize_server);
        init_obj.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);

        return init_obj.init();
    }
}