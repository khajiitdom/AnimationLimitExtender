# ALE Pandora 5000 v0.1.1 — alat uji untuk MO2

Target alat ini adalah mengosongkan 5.000 entri dalam masing-masing roster DefaultMale dan DefaultFemale dengan menyatukan dua jalur ke file animasi yang sama persis. Keduanya merupakan project terpisah. Angkanya tidak dijumlahkan. Batas native tetap sama dan tidak ada jaminan 5.000 slot dapat dipakai di game. Alat ini terpisah dari DLL ALE. Tidak perlu menyalakan uji donor.

## Perbaikan v0.1.1

Versi 0.1.0 dapat menghentikan proses inisialisasi plugin dengan SystemExit 2 saat MO2 dibuka. Ganti file lama dengan file bernama sama. Cukup salin ALE_Pandora_5000.py ke folder plugins. Tidak perlu menjalankan Pandora lagi untuk perbaikan ini. Jika plugin dinonaktifkan setelah error, aktifkan kembali dari pengaturan plugin MO2.

## Cara pakai

1. Gunakan profil MO2 uji dengan output Pandora aktif dan OAR asli. Nonaktifkan patch ALE sebelumnya, termasuk R1, R2 dan Q7 Positive Control. Tutup Skyrim dan Pandora. Jika perlu, buat output Pandora untuk daftar mod yang ingin diuji sebelum memindai. Jangan jalankan game dulu jika daftar ini pernah memunculkan peringatan OAR.
2. Tutup MO2. Salin file ALE_Pandora_5000.py ke folder plugins di samping ModOrganizer.exe. Gunakan MO2 dengan plugin Python dan PyQt6 yang aktif. ZIP alat ini tidak dipasang sebagai mod Skyrim.
3. Buka MO2. Pilih menu Tools atau ikon alat, lalu ALE Pandora 5000. Pilih Desktop atau folder laporan di luar Data, mods dan Overwrite. Jangan mengganti profil, menjalankan generator, atau mengubah file selama pemrosesan. Membaca graph besar bisa membuat jendela tidak merespons sementara.
4. Buka folder ALE-5000-... yang baru dibuat dan lihat ALE-5000-report.json. Angka verified_pairs adalah pasangan HKX yang lolos. Jika kurang dari 5.000, alat hanya membuat laporan. missing_or_archived berarti file tidak terlihat sebagai HKX lepas. File arsip BSA tidak diekstrak. Jangan memaksa kelulusan.
5. Jika ada minimal 5.000 pasangan, tombol Yes membuat ALE-Pandora-5000-TEST.zip di folder laporan. ZIP ini hanya berisi tiga file HKX keluaran. Tidak ada file mod yang ditimpa atau dihapus. Alat tidak mengaktifkannya otomatis.

## Uji dan pemulihan

Pasang ZIP keluaran sebagai mod baru pada profil uji. Pastikan ketiga HKX milik patch menang atas output Pandora di tab Data. Jangan gabung dengan output Pandora. Perubahan ini eksperimental. Ada risiko T-pose, crash, referensi path eksternal yang rusak, atau perilaku graph yang belum terdeteksi. Jangan simpan game pada sesi pengujian.

Bandingkan daftar mod yang sama dengan dan tanpa patch, termasuk jumlah entri registrasi per project di AnimationLimitExtender.runtime.log. Jangan anggap hilangnya peringatan sebagai bukti semua animasi berjalan. Cek idle, gerakan, serta event yang memakai kedua jalur dari beberapa pasangan yang tercantum di laporan. Jangan gunakan DLL eksperimen donor untuk menguji patch bersamaan. Setelah selesai, keluar dari game dan nonaktifkan patch. Untuk menghapus alat, tutup MO2 dan hapus hanya file plugin yang tadi disalin.

Setiap kali mod animasi atau output Pandora berubah, nonaktifkan patch lama lalu buat ulang dari nol. Versi yang salah bisa menghasilkan T-pose atau crash.

## Batas dan pemeriksaan teknis

- Hanya packfile Pandora Skyrim SE 64-bit v8 dengan layout yang dikenali. Folder sumber saat ini terbatas pada lima keluarga port yang ditemukan di contoh pengguna. Nama sama saja tidak cukup. Pasangan harus cocok byte demi byte di kedua lokasi. Alat memeriksa ulang file sebelum menulis ZIP.
- Hanya satu pasangan per basename yang tidak ambigu. Kedua project harus sepakat, file harus aktif, dan hanya satu clip master boleh merujuk alias. Nama dengan konflik OAR/DAR yang terlihat dilewati. Indeks yang dihapus harus berada di atas indeks clip tersimpan maksimum yang ditemukan pada folder Behaviors. Data eksternal, BSA, pencarian lewat skrip, dan konsumen indeks lain tidak bisa divalidasi sepenuhnya.
- Jalur lama di master diarahkan ke jalur kembar yang sudah ada. Kedua daftar nama memakai nama kembar di posisi yang lebih awal dan menghapus entri kembar yang lebih akhir. Offset fixup dibangun ulang. Alat memeriksa isi roster, semua nama clip dan indeks clip tersimpan setelah penulisan. Indeks roster pada bagian setelah penghapusan dapat bergeser. Urutan binding ketika game berjalan belum terbukti.
- Kompresi ini hanya membantu jika ada salinan identik. Menambahkan 5.000 file berbeda tanpa duplikat tetap memerlukan backend native tambahan.
- Mode CLI opsional hanya tersedia di repositori melalui cli/run.py. Simpan folder cli di luar plugins MO2. Gunakan Python 3.10+ yang diluncurkan lewat MO2 agar Data gabungan terlihat. Sesuaikan jalur. Tanpa --build, hanya laporan dibuat.

    python cli/run.py --data "D:\Skyrim Special Edition\Data" --out "D:\Laporan" --build
