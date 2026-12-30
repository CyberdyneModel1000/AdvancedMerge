# 우클릭 메뉴용 패키지(AdvancedMergeShell.msix)와 인증서(AdvancedMerge.cer)를 만든다.
#
# 사용법: python3 make_package.py 출력폴더
# 필요한 것: openssl, osslsigncode
#
# 부를 때마다 인증서를 새로 만들어 서명하고 개인키는 바로 지운다. 개인키가 남지 않으므로
# 이 인증서를 믿는 PC 에서 다른 것이 같은 이름으로 서명될 수 없다. 대신 패키지를 다시 만들면
# 설치 프로그램이 새 인증서를 한 번 더 등록한다. AppxManifest.xml 이 바뀔 때만 다시 만들면 된다.

import base64
import hashlib
import os
import subprocess
import sys
import tempfile
import zipfile

BLOCK = 65536
CONTENT_TYPES = (
    '<?xml version="1.0" encoding="UTF-8"?>'
    '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
    '<Default Extension="png" ContentType="image/png"/>'
    '<Default Extension="xml" ContentType="application/vnd.ms-appx.manifest+xml"/>'
    '<Override PartName="/AppxBlockMap.xml" ContentType="application/vnd.ms-appx.blockmap+xml"/>'
    '</Types>')


def make_block_map(files):
    # 압축하지 않고 넣으므로 조각마다 해시만 적으면 된다
    text = ('<?xml version="1.0" encoding="UTF-8" standalone="no"?>'
            '<BlockMap xmlns="http://schemas.microsoft.com/appx/2010/blockmap"'
            ' HashMethod="http://www.w3.org/2001/04/xmlenc#sha256">')
    for name, data in files:
        header = 30 + len(name.encode('utf-8'))
        text += f'<File Name="{name}" Size="{len(data)}" LfhSize="{header}">'
        for begin in range(0, len(data), BLOCK):
            digest = hashlib.sha256(data[begin:begin + BLOCK]).digest()
            text += f'<Block Hash="{base64.b64encode(digest).decode()}"/>'
        text += '</File>'
    return text + '</BlockMap>'


def make_certificate(folder):
    key = os.path.join(folder, 'key.pem')
    certificate = os.path.join(folder, 'cert.pem')
    subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:3072', '-sha256', '-days', '3650', '-nodes',
                    '-subj', '/CN=AdvancedMerge', '-keyout', key, '-out', certificate,
                    '-addext', 'basicConstraints=critical,CA:FALSE',
                    '-addext', 'keyUsage=critical,digitalSignature',
                    '-addext', 'extendedKeyUsage=critical,codeSigning'], check=True, capture_output=True)
    return key, certificate


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    output = sys.argv[1]
    files = []
    for name in ('AppxManifest.xml', 'logo.png'):
        with open(os.path.join(here, name), 'rb') as f:
            files.append((name, f.read()))

    with tempfile.TemporaryDirectory() as folder:
        unsigned = os.path.join(folder, 'unsigned.msix')
        with zipfile.ZipFile(unsigned, 'w', zipfile.ZIP_STORED) as package:
            for name, data in files:
                package.writestr(zipfile.ZipInfo(name), data)
            package.writestr(zipfile.ZipInfo('AppxBlockMap.xml'), make_block_map(files))
            package.writestr(zipfile.ZipInfo('[Content_Types].xml'), CONTENT_TYPES)

        key, certificate = make_certificate(folder)
        signed = os.path.join(output, 'AdvancedMergeShell.msix')
        if os.path.exists(signed):
            os.remove(signed)
        subprocess.run(['osslsigncode', 'sign', '-certs', certificate, '-key', key, '-h', 'sha256',
                        '-in', unsigned, '-out', signed], check=True)
        subprocess.run(['openssl', 'x509', '-in', certificate, '-outform', 'der',
                        '-out', os.path.join(output, 'AdvancedMerge.cer')], check=True)
        subprocess.run(['osslsigncode', 'verify', '-CAfile', certificate, '-in', signed], check=False)


if __name__ == '__main__':
    main()
