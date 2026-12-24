"""Importer isolation, playlist compatibility, exact argv and cached paging."""
import json, os, pathlib, subprocess, tempfile
worker = pathlib.Path('build/greenlink-catalog').resolve()
with tempfile.TemporaryDirectory() as tmp:
    root = pathlib.Path(tmp)
    home = root / 'retro arch'
    (home / 'cores').mkdir(parents=True)
    cfg = home / '.home/.config/retroarch'
    cfg.mkdir(parents=True)
    original_cfg='video_driver = "gl"\naspect_ratio_index = "23"\ncustom_viewport_width = "1920"\ncustom_viewport_height = "1080"\n'
    (cfg / 'retroarch.cfg').write_text(original_cfg)
    roms = home / 'roms/NES'
    roms.mkdir(parents=True)
    core = home / 'cores/fceumm_libretro.so'
    core.write_bytes(b'fixture')
    for i in range(8): (roms / f'Game {i}.nes').write_bytes(b'NES\x1a')
    unsafe_name = roms / 'literal $(touch INJECTED); name.nes'
    unsafe_name.write_bytes(b'NES\x1a')
    (roms / 'unknown.zip').write_bytes(b'archive')
    (home / 'roms/unknown.zip').write_bytes(b'archive')  # ambiguous ZIP skipped
    neo = home / 'roms/NeoGeo'
    neo.mkdir(parents=True)
    (neo / 'neogeo.zip').write_bytes(b'user-provided BIOS fixture')
    (neo / 'mslug.zip').write_bytes(b'ROM fixture')
    (home / 'cores/fbneo_libretro.so').write_bytes(b'core fixture')
    (home / 'roms/missing.gba').write_bytes(b'fixture') # missing core remains discoverable
    (cfg / 'content_history.lpl').write_text(json.dumps({'items':[{'path':str(unsafe_name),'label':'Exact title','core_path':str(core)}]}))
    (cfg / 'content_favorites.lpl').write_text(f'{roms / "Game 0.nes"}\nLegacy title\n{core}\nFCEUmm\n0|crc\nNES.lpl\n')
    env = {**os.environ, 'FLXTR_RETROARCH_HOME': str(home), 'FLXTR_NO_ART':'1'}
    def run(page=1, refresh=0):
        p = subprocess.run([str(worker),'games',str(page),'',str(refresh),'0','0'],cwd=root,env=env,capture_output=True,text=True,check=True)
        return p.stdout
    assert 'total=12' in run(refresh=1)
    games = json.loads((root / 'games.json').read_text())
    assert len({g['rom'] for g in games}) == 12
    assert not any(g['rom'].endswith('/neogeo.zip') for g in games)
    assert any(g['rom'].endswith('/mslug.zip') and g['core'].endswith('fbneo_libretro.so') for g in games)
    assert 'total=12' in run(2)
    stamp=(root/'games.json').stat().st_mtime_ns
    run(); assert (root/'games.json').stat().st_mtime_ns == stamp
    index=next(i for i,g in enumerate(games,1) if g['rom']==str(unsafe_name))
    runtime=home/'retroarch.exec'
    runtime.write_text('#!/usr/bin/env python3\nimport json,sys,pathlib,os\npathlib.Path("runtime-env.json").write_text(json.dumps(dict(os.environ)))\npathlib.Path("argv.json").write_text(json.dumps(sys.argv[1:]))\n')
    runtime.chmod(0o755)
    (root/'game-request').write_text(f'{index} 4 6\n')
    subprocess.run([str(worker),'--run-game'],cwd=root,env=env,check=True)
    args=json.loads((home/'argv.json').read_text())
    assert args[-3:] == ['--libretro',str(core),str(unsafe_name)] and '--menu' not in args
    assert not (home/'INJECTED').exists() and not (root/'game-request').exists()
    assert 'input_enable_hotkey_btn = "4"' in (root/'game-runtime.cfg').read_text()
    assert 'input_player1_joypad_index = "0"' in (root/'game-runtime.cfg').read_text()
    assert 'input_player2_joypad_index = "1"' in (root/'game-runtime.cfg').read_text()
    assert 'savestate_auto_load = "false"' in (root/'game-runtime.cfg').read_text()
    # Bundled builds never replace system cores; explicit choices take priority.
    bundled=root/'cores';bundled.mkdir()
    fast=bundled/'snes9x2005_flxtr_libretro.so';fast.write_bytes(b'fixture')
    stock=home/'cores/snes9x2005_libretro.so';stock.write_bytes(b'fixture')
    snes=roms/'Test.sfc';snes.write_bytes(b'fixture')
    (root/'games.json').write_text(json.dumps([{'title':'Test','rom':str(snes),'core':str(stock)}]))
    def launch():
        (root/'game-request').write_text('1 4 6\n')
        subprocess.run([str(worker),'--run-game'],cwd=root,env=env,check=True)
        return json.loads((home/'argv.json').read_text())
    # The map-clone preference is read from durable settings, then passed only
    # to the selected SoM proxy process (launcher updates cannot drop it).
    saved_games=(root/'games.json').read_text()
    proxy=home/'cores/som_ai_proxy_libretro.so';proxy.write_bytes(b'proxy fixture')
    (root/'games.json').write_text(json.dumps([{'title':'SoM','rom':str(snes),'core':str(proxy)}]))
    (root/'settings.cfg').write_text('som_map_clones=1\n')
    launch()
    assert json.loads((home/'runtime-env.json').read_text())['FLXTR_SOM_MAP_CLONES']=='1'
    (root/'settings.cfg').write_text('som_map_clones=0\n')
    launch()
    assert 'FLXTR_SOM_MAP_CLONES' not in json.loads((home/'runtime-env.json').read_text())
    # Turbo set to the SoM core: the standalone SOM Ultimate when installed,
    # else the older proxy, and then the log says so.
    turbo=root/'Secret of Mana, Turbo.smc';turbo.write_bytes(b'ROM fixture')
    (root/'games.json').write_text(json.dumps([{'title':'SoM','rom':str(turbo),'core':str(proxy)}]))
    identity=14695981039346656037
    for byte in str(turbo).encode():identity=((identity^byte)*1099511628211)&0xffffffffffffffff
    (root/'rom-cores.tsv').write_text(f'{identity:016x}\tsom_ai_proxy\n')
    experimental=home/'cores/experimental';experimental.mkdir()
    (experimental/'som_ai_proxy_libretro.so').write_bytes(b'proxy fixture')
    def launch_log():
        (root/'game-request').write_text('1 4 6\n')
        done=subprocess.run([str(worker),'--run-game'],cwd=root,env=env,check=True,capture_output=True,text=True)
        return json.loads((home/'argv.json').read_text())[-2],done.stderr
    core,log=launch_log();assert core.endswith('experimental/som_ai_proxy_libretro.so') and 'OLD PROXY' in log,(core,log)
    (experimental/'som_ultimate_libretro.so').write_bytes(b'core fixture')
    core,log=launch_log();assert core.endswith('experimental/som_ultimate_libretro.so') and 'OLD PROXY' not in log,(core,log)
    # Picked by its own name, it is found in the same folder.
    (root/'rom-cores.tsv').write_text(f'{identity:016x}\tsom_ultimate\n')
    core,log=launch_log();assert core.endswith('experimental/som_ultimate_libretro.so') and 'OLD PROXY' not in log,(core,log)
    assert 'FLXTR_SOM_AI_TEST' in json.loads((home/'runtime-env.json').read_text())
    (root/'rom-cores.tsv').unlink();turbo.unlink()
    (root/'games.json').write_text(saved_games)
    (root/'settings.cfg').unlink()
    assert launch()[-2]==str(fast)
    assert 'video_fullscreen_x = "0"' in (root/'game-runtime.cfg').read_text()
    assert 'video_fullscreen_y = "0"' in (root/'game-runtime.cfg').read_text()
    for height,width in [(240,320),(540,960),(720,1280),(1080,1920),(0,0),(480,640)]:
        (root/'settings.cfg').write_text(f'game_output={height}\n')
        launch()
        runtime_config=(root/'game-runtime.cfg').read_text()
        if height:
            assert f'video_fullscreen_x = "{width}"' in runtime_config
            assert f'video_fullscreen_y = "{height}"' in runtime_config
            assert 'video_windowed_fullscreen = "false"' in runtime_config
        else:
            assert 'video_fullscreen_x = "0"' in runtime_config and 'video_fullscreen_y = "0"' in runtime_config
    assert (cfg/'retroarch.cfg').read_text()==original_cfg
    assert 'video_shader_enable = "false"' in (root/'game-runtime.cfg').read_text()
    for mode in (0,1):
        (root/'settings.cfg').write_text(f'game_output=480\ngame_view={mode}\n')
        launch()
        config=(root/'game-runtime.cfg').read_text()
        if mode==0:
            assert 'aspect_ratio_index = "22"' in config and 'custom_viewport_width = "0"' in config
        else:
            assert 'aspect_ratio_index = "23"' in config
            assert 'custom_viewport_width = "640"' in config and 'custom_viewport_height = "480"' in config
        assert f'video_force_aspect = "{str(mode==0).lower()}"' in config
        assert 'video_scale_integer = "false"' in config
    fixture=pathlib.Path('build/geometry-fixture_libretro.so').resolve()
    subprocess.run(['cc','-shared','-fPIC','-std=c99','-Wall','-Wextra','-Werror','tests/libretro_geometry_fixture.c','-o',str(fixture)],check=True)
    old=fast.read_bytes();fast.write_bytes(fixture.read_bytes())
    (root/'settings.cfg').write_text('game_output=240\ngame_view=2\n')
    launch()
    pixel=(root/'game-runtime.cfg').read_text()
    assert 'aspect_ratio_index = "23"' in pixel
    for key,value in [('x',32),('y',8),('width',256),('height',224)]:
        assert f'custom_viewport_{key} = "{value}"' in pixel
    env['SDL_VIDEODRIVER']='dummy'
    (root/'settings.cfg').write_text('game_output=0\ngame_view=2\n')
    launch()
    geometry=next(line.split() for line in (root/'game-geometry.txt').read_text().splitlines() if line.startswith('FLXTR_GEOMETRY '))
    display_w,display_h=map(int,geometry[3:5])
    assert abs(float(geometry[5])-4/3)<1e-4
    native_pixel=(root/'game-runtime.cfg').read_text()
    assert f'custom_viewport_x = "{(display_w-256)//2}"' in native_pixel
    assert f'custom_viewport_y = "{(display_h-224)//2}"' in native_pixel
    assert 'SDL_PE_GFX_RESOLUTION' not in json.loads((home/'runtime-env.json').read_text())
    # Steam Link: the display plane stretches the framebuffer to the 16:9 TV,
    # so 640x480 pixels are 4/3 wide and viewports are aspect-corrected.
    env['FLXTR_HW_SCALER']='1'
    for output,view,viewport in [(480,0,(80,0,480,480)),(480,1,(0,0,640,480)),(480,3,(96,16,448,448)),
                                 (480,2,(224,128,192,224)),(240,0,(80,0,480,480))]:
        (root/'settings.cfg').write_text(f'game_output={output}\ngame_view={view}\n')
        launch()
        hw=(root/'game-runtime.cfg').read_text()
        assert json.loads((home/'runtime-env.json').read_text())['SDL_PE_GFX_RESOLUTION']=='640x480'
        assert 'video_fullscreen_x = "640"' in hw and 'video_fullscreen_y = "480"' in hw
        assert 'aspect_ratio_index = "23"' in hw and 'video_scale_integer = "false"' in hw
        for key,value in zip(('x','y','width','height'),viewport):
            assert f'custom_viewport_{key} = "{value}"' in hw,(output,view,key,hw)
    # Square 16:9 framebuffers keep RetroArch's own scaling.
    for output,width in [(540,960),(720,1280)]:
        (root/'settings.cfg').write_text(f'game_output={output}\ngame_view=0\n')
        launch()
        hw=(root/'game-runtime.cfg').read_text()
        assert json.loads((home/'runtime-env.json').read_text())['SDL_PE_GFX_RESOLUTION']==f'{width}x{output}'
        assert 'aspect_ratio_index = "22"' in hw and f'video_fullscreen_x = "{width}"' in hw
        assert 'audio_latency = "128"' in hw
    # Native output leaves the framebuffer alone.
    (root/'settings.cfg').write_text('game_output=0\ngame_view=0\n')
    launch()
    assert 'SDL_PE_GFX_RESOLUTION' not in json.loads((home/'runtime-env.json').read_text())
    assert 'audio_latency' not in (root/'game-runtime.cfg').read_text()
    del env['FLXTR_HW_SCALER']
    (root/'settings.cfg').write_text('game_output=240\ngame_view=2\n')
    (root/'games.json').write_text(json.dumps([{'title':'Large','rom':str(roms/'Large.sfc'),'core':str(stock)}]))
    (roms/'Large.sfc').write_bytes(b'fixture');(root/'game-request').write_text('1 4 6\n')
    failed=subprocess.run([str(worker),'--run-game'],cwd=root,env=env,capture_output=True)
    assert failed.returncode==2 and 'CHOOSE FIT' in (root/'game-error.txt').read_text()
    (root/'games.json').write_text(json.dumps([{'title':'Test','rom':str(snes),'core':str(stock)}]))
    fast.write_bytes(old);(root/'settings.cfg').write_text('game_output=480\ngame_view=0\n')

    (root/'game-cores.tsv').write_text('1\tTest\tsnes9x2005\n')
    assert launch()[-2]==str(stock)
    (root/'game-cores.tsv').write_text('1\tTest\tsnes9x2005_flxtr\n')
    assert launch()[-2]==str(fast)
    (root/'game-cores.tsv').unlink()
    def identity(path):
        value=14695981039346656037
        for char in str(path).encode():
            value=((value^char)*1099511628211)&((1<<64)-1)
        return f'{value:016x}'
    (root/'rom-cores.tsv').write_text(identity(snes)+'\tsnes9x2005\n')
    # Stable preferences survive friendly title aliases and changed import IDs.
    (root/'games.json').write_text(json.dumps([{'title':'Unused','rom':str(unsafe_name),'core':str(core)},{'title':'Renamed SNES label','rom':str(snes),'core':str(fast)}]))
    (root/'game-request').write_text('2 4 6\n')
    subprocess.run([str(worker),'--run-game'],cwd=root,env=env,check=True)
    assert json.loads((home/'argv.json').read_text())[-2]==str(stock)
    (root/'rom-cores.tsv').unlink()
    (root/'games.json').write_text(json.dumps([{'title':'Test','rom':str(snes),'core':str(stock)}]))
    fast.unlink();assert launch()[-2]==str(stock)
    native=root/'retroarch-libs';native.mkdir()
    (native/'libSDL2-2.0.so.0').write_bytes(b'fixture')
    env['LD_LIBRARY_PATH']='/existing/search/path'
    launch()
    assert json.loads((home/'runtime-env.json').read_text())['LD_LIBRARY_PATH']==str(native)+':/existing/search/path'
    assert env['LD_LIBRARY_PATH']=='/existing/search/path'
    env['FLXTR_USE_SYSTEM_SDL']='1';launch()
    assert json.loads((home/'runtime-env.json').read_text())['LD_LIBRARY_PATH']=='/existing/search/path'
    del env['FLXTR_USE_SYSTEM_SDL']
    neo_core=home/'cores/fbalpha2012_neogeo_libretro.so';neo_core.write_bytes(b'fixture')
    (root/'games.json').write_text(json.dumps([{'title':'Neo','rom':str(neo/'mslug.zip'),'core':str(neo_core)}]))
    assert launch()[-2]==str(neo_core)
    assert 'video_shader_enable = "false"' in (root/'game-runtime.cfg').read_text()
    (neo/'neogeo.zip').unlink()
    (root/'game-request').write_text('1 4 6\n')
    assert subprocess.run([str(worker),'--run-game'],cwd=root,env=env).returncode==2
    assert 'NEO GEO BIOS MISSING' in (root/'game-error.txt').read_text()
    (root/'game-request').write_text('99999 4 6\n')
    assert subprocess.run([str(worker),'--run-game'],cwd=root,env=env).returncode==2
print('PASS: JSON/legacy import, deduplication, bounded paging, unknown core exclusion, exact argv and exit hotkeys')
