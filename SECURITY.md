# Security Policy

RadukCapture is a personal hobby project maintained by one person. It is provided as is, with no warranty and no guaranteed response times.

## Supported Versions

Only the current `master` branch is supported. Fixes land on `master`, and there are no backports to older builds or tags. If you are running an older build, pull the latest `master` and rebuild before reporting.

| Version              | Supported          |
| -------------------- | ------------------ |
| Latest `master`      | :white_check_mark: |
| Older builds or tags | :x:                |

## Reporting a Vulnerability

Report security issues the same way as any other problem: open an issue in this repository's Issues tab.

Please include:

- What you found and where (file, function, or feature)
- Steps to reproduce it
- The commit or build you were running
- What an attacker could do with it, if you know

Please do not post working exploit code, credentials, or personal data in a public issue. Describe the problem, and the details can be worked out in the issue.

### What to expect

- **Acknowledgment:** issues are read as time allows. Expect a first reply within about two weeks.
- **Accepted:** the fix is made on `master`, the issue is closed with a reference to the fixing commit, and the reporter is credited unless they ask not to be.
- **Declined:** the issue is closed with a short explanation, for example when it is out of scope or cannot be reproduced.

### Scope

In scope: the RadukCapture application code in this repository.

Out of scope: third-party drivers, SDKs, and tools that RadukCapture uses, such as camera and mount vendor software. Report those to their own maintainers.
