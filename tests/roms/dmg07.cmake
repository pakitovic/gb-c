# Four captures of a real Four Player Adapter, replayed against the library
# (tests/dmg07/replay.c; docs/research/phase-17.md, D7). They are no ROMs,
# but they are fetched, verified and cached as the ROMs are.
#
# bbbbbr, the author of Pan Docs' chapter, recorded them; the repository's
# sources are in the public domain (bbbbbr/gbdk-gb-4-player). Each .sal is
# a ZIP archive.

set(gb_dmg07_captures "https://raw.githubusercontent.com/bbbbbr/\
gbdk-gb-4-player/44296d1fcd76b7d991189a5cdee3cdc3512e8c03/\
hardware_data_and_notes/logic_analyzer_captures/\
DMG-07%204%20Player%20Adapter%20-%20Transmission%20mode%20timing%20-%20")

# gb_dmg07_capture(<size> <rest of the name> <sha256> <bytes> <returns>):
# bytes and returns as replay.c explains them.
function(gb_dmg07_capture size file sha256 bytes returns)
  gb_rom_source(dmg07-capture-${size}
    URL "${gb_dmg07_captures}${file}"
    SHA256 ${sha256}
    PATHS digital-4.bin digital-5.bin digital-6.bin)
  gb_rom_source_status(dmg07-capture-${size} dir status)
  add_test(NAME dmg07-replay-size-${size}
    COMMAND dmg07-replay "${dir}" ${size} ${bytes} ${returns})
  set_tests_properties(dmg07-replay-size-${size} PROPERTIES
    SKIP_RETURN_CODE 77
    LABELS "phase17;dmg07")
endfunction()

gb_dmg07_capture(1 "1%20byte%20per%20console%20-%204%20byte%20packet%20\
size%20-%20speed%20step%2001%20to%20FF%20and%20down.sal"
  e0e7b7c32f0ab9565ae3536d741f5e46388c6e26d3e5c92bed05c98e98f44085
  91356 46)
gb_dmg07_capture(2 "2%20byte%20per%20console%20-%208%20byte%20packet%20\
size%20-%20speed%20step%2001%20to%20FF%20and%20down.sal"
  57822e8bef819310498116ad2933c703de1b4fdbc9ecf33f6c9b3b8b35e0a060
  67822 5)
gb_dmg07_capture(3 "3%20byte%20per%20console%20-%2012%20byte%20packet%20\
size%20-%20speed%20step%2001%20to%20FF%20and%20down%20V2.sal"
  fb0b38bd3e12cc314ce9651169f230a87694f662e01ec902351134879356ed8f
  46008 0)
gb_dmg07_capture(4 "4%20byte%20per%20console%20-%2016%20byte%20packet%20\
size%20-%20speed%20step%2001%20to%20FF%20and%20down.sal"
  d617c4f849a58f003747fd2676bab7172e29ae05d507dee9d8c43ba3a0777820
  133708 81)
