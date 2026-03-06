// ============================================================================
// sobp_solver.C — Optimizador de Pesos para SOBP Clinico
// ============================================================================
//
// DESCRIPCION:
//   Calcula automaticamente los pesos w_i que deben aplicarse a cada capa
//   de energia para obtener un SOBP (Spread Out Bragg Peak) con dosis
//   uniforme en la region del tumor.
//
// ALGORITMO (iteracion de correccion):
//   1. Normalizar cada curva de Bragg a pico = 1.0
//   2. Asignar peso inicial = 1.0 a todas las capas
//   3. Iterar N veces:
//      a. Calcular SOBP = sum(w_i * Bragg_i)
//      b. Para cada capa i, evaluar SOBP en el pico de Bragg_i
//      c. Correccion: w_i *= (0.8 + 0.2 * D_target / D_actual)
//      d. Limitar w_i a [0.01, 2.0]
//   4. Calcular metricas de calidad del SOBP resultante
//
// USO:
//   - Requiere archivos raw_[E]MeV_*.root en ../build/output/
//   - Ejecutar: root -l sobp_solver.C
//   - Copiar el vector de pesos en sobp_auto.C
//
// SALIDAS:
//   sobp_solved.png        — Graficas de curvas y SOBP final
//   sobp_weights.txt       — Archivo con pesos optimizados y metricas
//
// ============================================================================

#include <TCanvas.h>
#include <TColor.h>
#include <TFile.h>
#include <TH1D.h>
#include <TLatex.h>
#include <TLegend.h>
#include <TLine.h>
#include <TList.h>
#include <TStyle.h>
#include <TSystemDirectory.h>
#include <TTree.h>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <numeric>
#include <vector>

void sobp_solver() {
  gStyle->SetOptStat(0);
  gStyle->SetPalette(kRainBow);
  gStyle->SetTitleFont(42, "XYT");
  gStyle->SetLabelFont(42, "XY");
  gStyle->SetFrameLineWidth(2);
  gStyle->SetPadGridX(kTRUE);
  gStyle->SetPadGridY(kTRUE);
  gStyle->SetPadLeftMargin(0.12);
  gStyle->SetPadBottomMargin(0.12);

  std::cout << "\n============================================================"
            << std::endl;
  std::cout << "   SOBP SOLVER — Optimizador de Pesos para SOBP Clinico"
            << std::endl;
  std::cout << "============================================================"
            << std::endl;

  // =========================================================================
  // SECCION 1: Cargar archivos ROOT del directorio output
  // =========================================================================
  TString dirPath = "../build/output/";
  TSystemDirectory dir(dirPath, dirPath);
  TList *files = dir.GetListOfFiles();
  std::vector<TString> filenames;
  std::vector<double> energies;

  if (!files) {
    std::cout << "ERROR: No se encontraron archivos en " << dirPath << std::endl;
    return;
  }

  TIter next(files);
  TSystemFile *file;
  while ((file = (TSystemFile *)next())) {
    TString fname = file->GetName();
    if (!file->IsDirectory() && fname.EndsWith(".root") &&
        fname.Contains("raw_")) {
      filenames.push_back(dirPath + fname);
      TString eStr = fname;
      eStr.ReplaceAll("raw_", "");
      if (eStr.Index("MeV") != -1)
        eStr = eStr(0, eStr.Index("MeV"));
      energies.push_back(eStr.Atof());
    }
  }

  int n = filenames.size();
  std::cout << " Archivos encontrados: " << n << std::endl;
  if (n < 2) {
    std::cout << "ERROR: Se necesitan al menos 2 archivos para SOBP." << std::endl;
    std::cout << "       Ejecuta run_sobp_mono.mac o run_sobp.mac primero." << std::endl;
    return;
  }

  // Ordenar por energia (menor a mayor: 128 MeV -> 150 MeV)
  std::vector<int> idx(n);
  std::iota(idx.begin(), idx.end(), 0);
  std::sort(idx.begin(), idx.end(),
            [&](int i, int j) { return energies[i] < energies[j]; });

  double eMin = energies[idx[0]];
  double eMax = energies[idx[n - 1]];
  std::cout << " Rango de energias   : " << eMin << " — " << eMax << " MeV" << std::endl;
  std::cout << " Numero de capas     : " << n << std::endl;

  // =========================================================================
  // SECCION 2: Cargar y normalizar histogramas de Bragg
  // =========================================================================
  std::cout << "\n[1/3] Cargando y normalizando curvas de Bragg..." << std::endl;

  std::vector<TH1D *> hDose(n);
  std::vector<int> peakBin(n);
  std::vector<double> peakX_vec(n);

  for (int i = 0; i < n; i++) {
    TFile *f = TFile::Open(filenames[idx[i]]);
    TTree *t = (TTree *)f->Get("raw_data");

    hDose[i] = new TH1D(Form("h_%d", i), "", 500, -15, 35);
    t->Draw(Form("x_pre>>h_%d", i), "edep*(volumeName==\"Phantom_phys\")", "goff");
    hDose[i]->SetDirectory(0);
    f->Close();

    hDose[i]->Smooth(2);

    // Buscar pico en la region del phantom (x > -5 cm evita ruido en entrada)
    hDose[i]->GetXaxis()->SetRangeUser(-5, 20);
    peakBin[i] = hDose[i]->GetMaximumBin();
    peakX_vec[i] = hDose[i]->GetBinCenter(peakBin[i]);
    double ph = hDose[i]->GetBinContent(peakBin[i]);
    hDose[i]->GetXaxis()->SetRangeUser(-15, 35);

    // Normalizar: pico = 1.0
    if (ph > 0)
      hDose[i]->Scale(1.0 / ph);

    std::cout << "   [" << i + 1 << "/" << n << "] "
              << energies[idx[i]] << " MeV -> pico en x="
              << Form("%.2f", peakX_vec[i]) << " cm" << std::endl;
  }

  // Definir region SOBP: desde el pico de la capa mas baja hasta el de la mas alta
  double xProximal = peakX_vec[0];    // borde proximal del SOBP (menor energia)
  double xDistal = peakX_vec[n - 1];  // borde distal del SOBP (mayor energia)
  double modWidth = xDistal - xProximal;

  std::cout << " Region SOBP         : " << xProximal << " — " << xDistal << " cm" << std::endl;
  std::cout << " Modulation width    : " << modWidth << " cm" << std::endl;

  // =========================================================================
  // SECCION 3: Algoritmo iterativo de optimizacion de pesos
  // =========================================================================
  std::cout << "\n[2/3] Optimizando pesos (200 iteraciones)..." << std::endl;

  TH1D *hTotal = new TH1D("hTotal", "SOBP", 500, -15, 35);
  std::vector<double> weights(n, 1.0);
  weights[n - 1] = 1.0; // La capa distal (mayor energia) tiene peso fijo = 1.0
  double targetDose = 1.0;

  for (int iter = 0; iter < 200; iter++) {
    hTotal->Reset();
    for (int i = 0; i < n; i++)
      hTotal->Add(hDose[i], weights[i]);

    // Ajustar pesos para igualar dosis en cada posicion de pico
    for (int i = 0; i < n - 1; i++) {
      double currentDose = hTotal->GetBinContent(peakBin[i]);
      if (currentDose > 0) {
        double correction = targetDose / currentDose;
        // Learning rate suave: 0.8 mantiene estabilidad, 0.2 aplica correccion
        weights[i] = weights[i] * (0.8 + 0.2 * correction);
        // Limitar pesos a rango fisicamente razonable
        if (weights[i] < 0.01) weights[i] = 0.01;
        if (weights[i] > 5.0)  weights[i] = 5.0;
      }
    }
  }

  // SOBP final con pesos optimos
  hTotal->Reset();
  for (int i = 0; i < n; i++)
    hTotal->Add(hDose[i], weights[i]);

  // =========================================================================
  // SECCION 4: Metricas de calidad del SOBP
  // =========================================================================

  // Calcular dosis media, max y min en la region SOBP (plateau)
  // Usamos el intervalo [xProximal, xDistal] menos 0.3 cm de margen
  double margin = 0.3;
  int bLeft = hTotal->FindBin(xProximal + margin);
  int bRight = hTotal->FindBin(xDistal - margin);

  double dMin = 1e9, dMax = -1e9, dSum = 0.;
  int nBinsPlateau = 0;
  for (int b = bLeft; b <= bRight; b++) {
    double d = hTotal->GetBinContent(b);
    if (d > 0) {
      if (d < dMin) dMin = d;
      if (d > dMax) dMax = d;
      dSum += d;
      nBinsPlateau++;
    }
  }
  double dMean = (nBinsPlateau > 0) ? dSum / nBinsPlateau : 0.;
  double uniformity = (dMean > 0) ? (dMax - dMin) / dMean * 100.0 : 999.;

  // Dosis en la entrada del phantom para razon SOBP/entrada
  int bEntry = hTotal->FindBin(-9.5);
  double dEntry = hTotal->GetBinContent(bEntry);
  double sobpRatio = (dEntry > 0) ? dMean / dEntry : 0.;

  std::cout << "\n------------------------------------------------------------" << std::endl;
  std::cout << " METRICAS DE CALIDAD DEL SOBP:" << std::endl;
  std::cout << "------------------------------------------------------------" << std::endl;
  std::cout << " Region del plateau    : " << xProximal + margin
            << " — " << xDistal - margin << " cm" << std::endl;
  std::cout << " Dosis media plateau   : " << dMean << std::endl;
  std::cout << " Dosis maxima plateau  : " << dMax << std::endl;
  std::cout << " Dosis minima plateau  : " << dMin << std::endl;
  std::cout << " Uniformidad           : " << Form("%.1f", uniformity)
            << "% (objetivo clinico < 5%)" << std::endl;
  std::cout << " Razon SOBP/entrada    : " << Form("%.2f", sobpRatio) << std::endl;
  std::cout << " Modulation width      : " << Form("%.1f", modWidth) << " cm" << std::endl;

  // =========================================================================
  // SECCION 5: Imprimir pesos optimizados en formato C++
  // =========================================================================
  std::cout << "\n============================================================" << std::endl;
  std::cout << " PESOS OPTIMIZADOS (copiar en sobp_auto.C):" << std::endl;
  std::cout << "============================================================" << std::endl;
  std::cout << "std::vector<double> weights" << n << " = {" << std::endl << "    ";
  for (int i = 0; i < n; i++) {
    std::cout << Form("%.4f", weights[i]);
    if (i < n - 1) std::cout << ", ";
    if ((i + 1) % 6 == 0 && i < n - 1) std::cout << std::endl << "    ";
  }
  std::cout << std::endl << "};" << std::endl;

  // Tabla de energias y pesos
  std::cout << "\n Tabla energia -> peso:" << std::endl;
  std::cout << " -----------------------------------------------" << std::endl;
  std::cout << "  i  |  Energia (MeV)  |  Peso     |  Pico (cm)" << std::endl;
  std::cout << " -----------------------------------------------" << std::endl;
  for (int i = 0; i < n; i++) {
    std::cout << Form("  %2d |    %6.1f       |  %.4f   |  %.2f\n",
                      i + 1, energies[idx[i]], weights[i], peakX_vec[i]);
  }
  std::cout << " -----------------------------------------------" << std::endl;

  // Guardar pesos a archivo texto
  {
    std::ofstream out("sobp_weights.txt");
    out << "# SOBP Optimized Weights\n";
    out << "# Energias: " << eMin << " — " << eMax << " MeV\n";
    out << "# N capas: " << n << "\n";
    out << "# Modulation width: " << modWidth << " cm\n";
    out << "# Uniformidad: " << Form("%.1f", uniformity) << "%\n";
    out << "# SOBP/entrada ratio: " << Form("%.2f", sobpRatio) << "\n";
    out << "#\n";
    out << "# indice\tenergia_MeV\tpeso\tpico_cm\n";
    for (int i = 0; i < n; i++) {
      out << Form("%d\t%.1f\t%.6f\t%.4f\n",
                  i + 1, energies[idx[i]], weights[i], peakX_vec[i]);
    }
    out << "#\n# Vector C++:\n";
    out << "std::vector<double> weights" << n << " = {";
    for (int i = 0; i < n; i++) {
      out << Form("%.4f", weights[i]);
      if (i < n - 1) out << ", ";
    }
    out << "};\n";
    out.close();
    std::cout << "\n Pesos guardados en: sobp_weights.txt" << std::endl;
  }

  // =========================================================================
  // SECCION 6: Graficas
  // =========================================================================
  TCanvas *c1 = new TCanvas("c1", "SOBP Solver", 1600, 700);
  c1->Divide(2, 1);

  // Panel 1: Curvas individuales normalizadas
  c1->cd(1);
  TH1D *hFrame1 = new TH1D("hFrame1",
    Form("Normalized Bragg Peaks (%.0f-%.0f MeV);Depth (cm);Normalized Dose (a.u.)",
         eMin, eMax),
    500, -15, 35);
  hFrame1->SetMaximum(1.3);
  hFrame1->SetMinimum(0);
  hFrame1->GetXaxis()->SetRangeUser(-12, 20);
  hFrame1->Draw();

  for (int i = 0; i < n; i++) {
    TH1D *hc = (TH1D *)hDose[i]->Clone(Form("hc_%d", i));
    hc->SetLineColor(TColor::GetColorPalette(i * 99 / (n > 1 ? n - 1 : 1)));
    hc->SetLineWidth(2);
    hc->SetFillColorAlpha(hc->GetLineColor(), 0.05);
    hc->Draw("HIST C SAME");
  }

  // Marcar region SOBP
  TLine *lProx = new TLine(xProximal, 0, xProximal, 1.25);
  lProx->SetLineColor(kRed + 1);
  lProx->SetLineStyle(2);
  lProx->SetLineWidth(2);
  lProx->Draw();

  TLine *lDist = new TLine(xDistal, 0, xDistal, 1.25);
  lDist->SetLineColor(kRed + 1);
  lDist->SetLineStyle(2);
  lDist->SetLineWidth(2);
  lDist->Draw();

  TLatex lat1;
  lat1.SetNDC();
  lat1.SetTextSize(0.032);
  lat1.DrawLatex(0.15, 0.88, Form("%d capas | %.0f-%.0f MeV | paso %.1f MeV",
                                   n, eMin, eMax,
                                   n > 1 ? (eMax - eMin) / (n - 1) : 0.));

  TLegend *leg1 = new TLegend(0.60, 0.72, 0.88, 0.88);
  leg1->SetBorderSize(0);
  leg1->SetFillStyle(0);
  leg1->AddEntry(lProx, "SOBP region", "l");
  leg1->Draw();

  // Panel 2: SOBP final con contribuciones individuales escaladas
  c1->cd(2);

  hTotal->SetLineWidth(4);
  hTotal->SetLineColor(kBlack);
  hTotal->SetTitle(Form("Optimized SOBP (%.0f-%.0f MeV);Depth (cm);Dose (a.u.)",
                        eMin, eMax));
  hTotal->GetXaxis()->SetRangeUser(-12, 20);
  hTotal->SetMinimum(0);
  hTotal->Draw("HIST C");

  for (int i = 0; i < n; i++) {
    TH1D *hc = (TH1D *)hDose[i]->Clone(Form("hcs_%d", i));
    hc->Scale(weights[i]);
    hc->SetLineColor(TColor::GetColorPalette(i * 99 / (n > 1 ? n - 1 : 1)));
    hc->SetLineWidth(1);
    hc->SetFillColorAlpha(hc->GetLineColor(), 0.1);
    hc->Draw("HIST C SAME");
  }
  hTotal->Draw("HIST C SAME"); // Redibujar encima

  // Marcar plateau con lineas de uniformidad
  TLine *lMean = new TLine(xProximal + margin, dMean, xDistal - margin, dMean);
  lMean->SetLineColor(kGreen + 2);
  lMean->SetLineWidth(2);
  lMean->SetLineStyle(2);
  lMean->Draw();

  TLine *lPMax = new TLine(xProximal + margin, dMax, xDistal - margin, dMax);
  lPMax->SetLineColor(kOrange + 2);
  lPMax->SetLineStyle(3);
  lPMax->SetLineWidth(1);
  lPMax->Draw();

  TLine *lPMin = new TLine(xProximal + margin, dMin, xDistal - margin, dMin);
  lPMin->SetLineColor(kOrange + 2);
  lPMin->SetLineStyle(3);
  lPMin->SetLineWidth(1);
  lPMin->Draw();

  TLatex lat2;
  lat2.SetNDC();
  lat2.SetTextSize(0.032);
  lat2.DrawLatex(0.14, 0.88, Form("Uniformidad: %.1f%% | MW: %.1f cm | SOBP/entrada: %.1f",
                                   uniformity, modWidth, sobpRatio));

  TLegend *leg2 = new TLegend(0.58, 0.65, 0.88, 0.88);
  leg2->SetBorderSize(0);
  leg2->SetFillStyle(0);
  leg2->AddEntry(hTotal, "SOBP Total", "l");
  leg2->AddEntry(lMean, Form("D_mean = %.2f", dMean), "l");
  leg2->AddEntry(lPMax, Form("D_max=%.2f, D_min=%.2f", dMax, dMin), "l");
  leg2->AddEntry((TObject *)0, Form("Uniform. = %.1f%%", uniformity), "");
  leg2->Draw();

  c1->SaveAs("sobp_solved.png");
  std::cout << "\n Plot SOBP -> sobp_solved.png" << std::endl;
  std::cout << "============================================================\n"
            << std::endl;
}
