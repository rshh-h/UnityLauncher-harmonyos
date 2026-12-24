from pathlib import Path
import shutil, sys
shutil.copytree(Path(sys.argv[1]) / 'lsteamclient/steamworks_sdk_150','win-layout',dirs_exist_ok=True)
p=Path('win-layout/steamclientpublic.h')
s=p.read_text()
assert s.count('#define VALVE_CALLBACK_PACK_SMALL\n')==1
p.write_text(s.replace('#define VALVE_CALLBACK_PACK_SMALL\n','#define VALVE_CALLBACK_PACK_LARGE\n'))
p=Path('generated/record_codecs.inc')
p.write_text(''.join(line for line in p.read_text().splitlines(True) if '_opaque_pthread_' not in line))
