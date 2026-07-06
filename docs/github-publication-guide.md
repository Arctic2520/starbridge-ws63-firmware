# GitHub Publication Guide

## 1. Create a GitHub Repository

1. Sign in to GitHub.
2. Select **New repository**.
3. Repository name recommendation: `starbridge-ws63-firmware`.
4. Add a short description:
   `WS63 master-controller and remote-node firmware for the StarBridge monitoring system.`
5. Select **Private** for the first upload.
6. Do not ask GitHub to create a README, .gitignore or license because they are already prepared locally.
7. Create the repository.

## 2. Connect the Local Repository

Open PowerShell in the repository directory:

```powershell
cd "C:\Users\32206\Desktop\cloud\WS63开源代码"
git remote add origin https://github.com/YOUR_NAME/starbridge-ws63-firmware.git
git push -u origin main
```

Replace `YOUR_NAME` with your GitHub account name.

GitHub may open a browser for authentication. Follow the browser prompt; do not place an access token in source files.

## 3. Review the Private Repository

Check these items on GitHub:

- The two firmware directories are present.
- README formatting is correct.
- Build products and local configuration files are absent.
- No board serial number, private key, access token or personal path is present.
- Source-file copyright notices remain intact.
- The repository description and topics are complete.

Recommended topics:

```text
ws63, sparklink, sle, embedded, liteos, iot, starbridge
```

## 4. Confirm Redistribution Terms

The repository includes platform-derived source files with HiSilicon copyright notices and a Bosch BSD-3-Clause driver. Confirm that the WS63 SDK terms permit public source redistribution.

After confirmation:

1. Add a root license that covers code you own.
2. Keep all third-party notices and original file headers.
3. Open **Settings → General → Danger Zone → Change repository visibility**.
4. Change the repository from Private to Public.

## 5. Future Updates

```powershell
git status
git add .
git commit -m "describe your change"
git push
```

Create feature branches for larger work:

```powershell
git switch -c feature/your-feature
git add .
git commit -m "feat: describe your feature"
git push -u origin feature/your-feature
```

