# Generate a small TLS trust store from PlatformIO's certifi installation.
# Only public root certificates matching the reviewed SHA256 fingerprints are included.
Import("env")
from pathlib import Path
import hashlib
import re
import ssl
import certifi

fingerprints = set("""
96bcec06264976f37460779acf28c5a7cfe8a3c0aae11a8ffcee05c0bddf08c6
69729b8e15a86efc177a57afb7171dfc64add28c2fca8cf1507e34453ccb1470
d947432abde7b7fa90fc2e6b59101b1280e0e1c7e4e40fa3c6887fff57a7f4cf
8d25cd97229dbf70356bda4eb3cc734031e24cf00fafcfd32dc76eb5841c7ea8
34d8a73ee208d9bcdb0d956520934b4e40e69482596e8b6f73c8426b010a6f48
349dfa4058c5e263123b398ae795573c4e1313c83fe68f93556cd5e8031b3c7d
4348a0e9444c78cb265e058d5e8944b4d84f9662bd26db257f8934a443c70161
cb3ccbb76031e5e0138f8dd39a23f9de47ffc35e43c1144cea27d46a5ab1cb5f
31ad6648f8104138c738f39ea4320133393e3a18cc02296ef97c2ac9ef6731d0
ebd41040e4bb3ec742c9e381d31ef2a41a48b6685c96e7cef3c1df6cd4331c99
cbb522d7b7f127ad6a0113865bdf1cd4102e7d0759af635a7cf4720dc963c53b
2cabeafe37d06ca22aba7391c0033d25982952c453647349763a3ab5ad6ccf69
""".split())
certs = re.findall(r"-----BEGIN CERTIFICATE-----.*?-----END CERTIFICATE-----", Path(certifi.where()).read_text(), re.S)
roots = [pem for pem in certs if hashlib.sha256(ssl.PEM_cert_to_DER_cert(pem)).hexdigest() in fingerprints]
if not roots:
    raise RuntimeError("No matching trusted public roots in certifi")
print("SkyDesk TLS root count:", len(roots))
out = Path(env.subst("$PROJECT_DIR")) / "include" / "trust.h"
out.write_text('#pragma once\nstatic const char ROOTS[] = R"PEM(' + "\n".join(roots) + '\n)PEM";\n')
