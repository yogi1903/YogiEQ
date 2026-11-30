# YogiEQ Windows x64 alpha driver for a test machine

This package contains the experimental stereo WaveRT driver and setup helper. Install it on a dedicated x64 Windows 10 version 2004+ or Windows 11 test machine configured for Microsoft driver test signing. A disposable VM with a USB DAC passed through to the guest can exercise the audio route. Take a snapshot first. The CI job creates a new short-lived lab certificate for each build and exports only its public key. Production systems use a separately Microsoft-signed driver package.

1. Install the matching YogiEQ desktop app from the same revision. Extract this entire driver artifact into its own directory. Use an elevated PowerShell in that directory.
2. Check the public certificate subject, thumbprint, expiry and build checksums. Compare them with the Actions artifact from the expected commit. Import the test certificate into the two local computer stores on your test machine.

       Get-PfxCertificate ./YogiEQ-lab.cer | Format-List Subject,Thumbprint,NotAfter
       Import-Certificate -FilePath ./YogiEQ-lab.cer -CertStoreLocation Cert:/LocalMachine/Root
       Import-Certificate -FilePath ./YogiEQ-lab.cer -CertStoreLocation Cert:/LocalMachine/TrustedPublisher

3. Confirm the test OS already permits test-signed kernel drivers. Use Microsoft's test-machine preparation instructions for your hypervisor and boot policy. Retail Secure Boot policy can block test signing. The setup helper leaves boot configuration untouched.
4. Run the signed setup executable from the extracted folder in Administrator PowerShell. Check that its signer matches the certificate from step 2 before running it.

       Get-AuthenticodeSignature .\bin\eq-device-setup.exe | Format-List Status,SignerCertificate
       .\bin\eq-device-setup.exe install (Resolve-Path .\driver\LocalEqWave.inf).Path

   The signed `install-driver.ps1` wrapper invokes the same command. In Windows Sound settings, select **YogiEQ Virtual Output** as the default to route system playback through YogiEQ. In YogiEQ select your physical DAC. For exclusive input testing, select the virtual output explicitly in a WASAPI-exclusive player. Play stereo 44.1 and 48 kHz material and check the reported source rate, negotiated output rate and discontinuity count.

   If Device Manager shows Code 52 (`CM_PROB_UNSIGNED_DRIVER`), Windows has blocked the kernel driver and the playback endpoint will be missing. Trusting the setup executable's certificate and loading a kernel driver are separate steps. Use the lab package in a Windows test-signing environment or use a Microsoft-signed driver for standard Windows installations.

5. To remove the device, stop the player and YogiEQ, then run `.\bin\eq-device-setup.exe remove` or `./uninstall-driver.ps1`. Restore the test VM snapshot to remove the test certificate, driver-store package and any test boot settings. On a persistent test machine remove only this artifact's certificate from Root and TrustedPublisher using its exact thumbprint, remove the matching LocalEqWave.inf OEM package with PnPUtil, and restore the original boot policy.

[Microsoft test-signing documentation](https://learn.microsoft.com/windows-hardware/drivers/install/the-testsigning-boot-configuration-option)
