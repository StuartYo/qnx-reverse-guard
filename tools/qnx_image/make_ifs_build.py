"""Write output/build/ifs.rg.build: the quick start IFS build file with its
search path pointed at the files extracted from the prebuilt ifs.bin
(~/ifs_x, linked into ~/ifs_fake under the paths the build file expects) and
one added boot script, rg_inject.sh. Called by tools/qnx_image/prepare.sh."""
import os, re, sys
img = os.path.expanduser("~/qnx800/images/qemu/qemu")
ext = os.path.expanduser("~/ifs_x/proc/boot")
fake = os.path.expanduser("~/ifs_fake")
qt = os.environ["QNX_TARGET"]
src = open(os.path.join(img, "output/build/ifs.build")).read().split("\n")
out, depth, missing, linked = [], 0, [], 0
for line in src:
    s = line.strip()
    if depth == 0 and s.startswith("[search="):
        out.append(f"[search={fake}:{qt}/x86_64/boot/sys:{qt}/x86_64]")
        continue
    opens = s.count("{") - s.count("\\}") - s.count("}") + s.count("\\}")
    if depth == 0 and s and not s.startswith("#") and not s.startswith("[+") and "{" not in s:
        body = re.sub(r"^\[[^\]]*\]\s*", "", s)
        is_link = "type=link" in s
        if body and not is_link and not body.startswith("["):
            if "=" in body:
                name, path = body.split("=", 1)
            else:
                name, path = os.path.basename(body), body
            name, path = name.strip(), path.strip()
            if not path.startswith("output/") and not path.startswith("local/"):
                cand = os.path.join(ext, os.path.basename(name))
                if os.path.exists(cand):
                    dst = os.path.join(fake, path.lstrip("/"))
                    os.makedirs(os.path.dirname(dst), exist_ok=True)
                    if not os.path.lexists(dst):
                        os.symlink(cand, dst)
                    linked += 1
                else:
                    missing.append(s)
    if s == "reopen /dev/ser1":
        out.append("    ksh /proc/boot/rg_inject.sh")
    out.append(line)
    depth += s.count("{") - s.count("}")
    if depth < 0: depth = 0
out.append("[perms=0555] rg_inject.sh = {")
out.append("#!/bin/sh")
out.append("# qnx-reverse-guard: give the host's ssh key root access (local QEMU image only)")
out.append("waitfor /data/home/root 20")
out.append("mkdir -p /data/home/root/.ssh")
out.append(f"echo '{open(os.path.expanduser('~/.ssh/id_ed25519.pub')).read().strip()}' > /data/home/root/.ssh/authorized_keys")
out.append("chmod 700 /data/home/root/.ssh; chmod 600 /data/home/root/.ssh/authorized_keys")
out.append("( waitfor /usr/bin/sshd 60; sleep 25; /usr/bin/sshd -f /etc/ssh/sshd_config -p 2200 -o ListenAddress=0.0.0.0 -o UsePAM=no -o PermitRootLogin=prohibit-password -o PasswordAuthentication=no -E /data/var/tmp/rg_sshd.log; echo rg_inject: root sshd on port 2200 rc=$?; cat /data/var/tmp/rg_sshd.log ) &")
out.append("echo rg_inject: ssh key installed")
out.append("}")
open(os.path.join(img, "output/build/ifs.rg.build"), "w").write("\n".join(out) + "\n")
print("linked", linked, "missing", len(missing))
for m in missing: print("  MISSING", m)
