# GitHub Publication Guide

## 1. Create a GitHub Repository

1. Sign in to GitHub.
2. Select **New repository**.
3. Repository name recommendation: `starbridge-ws63-firmware`.
4. Add a short description:
   `WS63 master-controller and remote-node firmware for the StarBridge monitoring system.`
5. Select **Public** for the reviewed repository.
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

## 3. Review the Repository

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

## 4. License Structure

The root MIT license covers project-authored portions. Bosch BMI270 files retain BSD-3-Clause. HiSilicon platform-derived files remain subject to their original notices and the applicable WS63 SDK terms. Keep all source headers, `LICENSE_SCOPE.md` and `THIRD_PARTY_NOTICES.md` intact.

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
