from pathlib import Path
import subprocess,sys,json,os
card=Path(sys.argv[1]).resolve()
assert card.is_mount() and (card/'CardPlay-ADV.bin').read_bytes()==Path('SD/CardPlay-ADV.bin').read_bytes()
def dialog(*args):
    r=subprocess.run(['kdialog','--title','CardPlay ADV',*args],stdout=subprocess.PIPE,text=True)
    if r.returncode:sys.exit('cancelled')
    return r.stdout.removesuffix('\n')
data=json.loads((card/'config.conf').read_text())
nets=[w['ssid'] for w in data[0]['wifi'] if w.get('ssid')]
choice=dialog('--menu','Выбери Wi-Fi 2,4 ГГц в сети этого ПК. Пароль потребуется в следующем окне.',*[str(x) for i,name in enumerate(nets) for x in (i,name)],'custom','Другая сеть')
ssid=dialog('--inputbox','Название сети') if choice=='custom' else nets[int(choice)]
password=dialog('--password','Пароль Wi-Fi. Сохранится открытым текстом только на microSD в cardplay.txt. Для открытой сети оставь пустым.')
if not 1<=len(ssid.encode())<=32 or len(password.encode())>64 or any(c in ssid+password for c in '\n\r'):sys.exit('invalid')
_,_,ip,key=Path('SD/cardplay.txt').read_text().splitlines()[:4]
out=card/'cardplay.txt'
content=f'{ssid}\n{password}\n{ip}\n{key}\n'.encode()
with out.open('xb') as f:
    f.write(content)
    f.flush()
    os.fsync(f.fileno())
assert out.read_bytes()==content
print('configuration verified')
