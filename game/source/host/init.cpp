module;

#include <godot_cpp/classes/node.hpp>

module game.host.init;

import game.world.block;
import game.world.block.redstone;
import game.world.block.block_data;
import game.world.block.normal_blocks;
import game.world.generation.cave;
import game.world.generation.biome;

namespace craftbuild {
	auto init_game() -> void {
		meta_registry::register_metadata("cutout");
        meta_registry::register_metadata("transparent");
        
        block_registry::register_block<Air>          ("Air"           , "");
        block_registry::register_block<Grass>        ("Grass Block"   , "grass_block.png");
        block_registry::register_block<Dirt>         ("Dirt"          , "dirt.png");
        block_registry::register_block<Stone>        ("Stone"         , "stone.png");
        block_registry::register_block<Pebble>       ("Pebble"        , "pebble.png");
        block_registry::register_block<OakLog>       ("Oak Log"       , "oak_log.png");
        block_registry::register_block<OakPlanks>    ("Oak Planks"    , "oak_planks.png");
        block_registry::register_block<OakLeaves>    ("Oak Leaves"    , "oak_leaves.png");
        block_registry::register_block<DiamondBlock> ("Diamond Block" , "diamond_block.png");
        block_registry::register_block<DiamondOre>   ("Diamond Ore"   , "diamond_ore.png");
        block_registry::register_block<Bedrock>      ("Bedrock"       , "bedrock.png");
        block_registry::register_block<RedstoneBlock>("Redstone Block", "redstone_block.png");
        block_registry::register_block<RedstoneDust> ("Redstone Dust" , "redstone_dust.glb");

        auto plains = Biome();
        plains.base_height = 5.0f;
        plains.base_noise = 0.1f;
        plains.detail_height = 4.0f;
        plains.detail_noise = 0.2f;
        plains.min_height = 40;

        auto normal = Biome();
        normal.base_height = 60.0f;
        normal.base_noise = 0.05f;
        normal.detail_height = 8.0f;
        normal.detail_noise = 0.5f;
        normal.min_height = 40;

        auto mountains = Biome();
        mountains.base_height = 140.0f;
        mountains.base_noise = 0.02f;
        mountains.detail_height = 35.0f;
        mountains.detail_noise = 0.15f;
        mountains.min_height = 40;

        auto jagged_peaks = Biome();
        jagged_peaks.base_height = 180.0f;
        jagged_peaks.base_noise = 0.01f;
        jagged_peaks.detail_height = 60.0f;
        jagged_peaks.detail_noise = 0.4f;
        jagged_peaks.min_height = 60;

        auto cherry_grove = Biome();
        cherry_grove.base_height = 50.0f;
        cherry_grove.base_noise = 0.08f;
        cherry_grove.detail_height = 15.0f;
        cherry_grove.detail_noise = 0.25f;
        cherry_grove.min_height = 45;

        biome_registry::register_biome("Plains", plains);
        biome_registry::register_biome("Normal", normal);
        biome_registry::register_biome("Mountains", mountains);
        biome_registry::register_biome("Jagged Peaks", jagged_peaks);
        biome_registry::register_biome("Cherry Grove", cherry_grove);

        cave_registry::register_cave("Large Cavern", { CaveType::CHEESE, 0.5f, 0.02f });
        cave_registry::register_cave("Standard Tunnel", { CaveType::SPAGHETTI, 0.45f, 0.05f });
        cave_registry::register_cave("Deep Noodle", { CaveType::NOODLE, 0.35f, 0.08f });
	}
}