from getpass import getpass
from pathlib import Path
import ipaddress
p=Path(__file__).with_name('SD')/'cardplay.txt'
_,_,ip,key=p.read_text().splitlines()[:4]
ssid=input('Название Wi-Fi 2.4 ГГц: ')
password=getpass('Пароль Wi-Fi (ввод скрыт): ')
if not 1<=len(ssid.encode())<=32 or len(password.encode())>64:
    raise SystemExit('Проверь длину названия и пароля')
ip=ipaddress.IPv4Address(input(f'Локальный IPv4 компьютера [{ip}]: ') or ip)
if not ip.is_private or ip.is_unspecified or ip.is_loopback:
    raise SystemExit('Укажи адрес ПК в домашней сети')
p.chmod(0o600)
p.write_text(f'{ssid}\n{password}\n{ip}\n{key}\n')
print('Скопируй содержимое папки SD в корень карты памяти.')
