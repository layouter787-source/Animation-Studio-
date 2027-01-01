package com.animationstudio;

import android.app.Activity;
import android.os.CancellationSignal;

import androidx.credentials.Credential;
import androidx.credentials.CredentialManager;
import androidx.credentials.CredentialManagerCallback;
import androidx.credentials.CustomCredential;
import androidx.credentials.GetCredentialRequest;
import androidx.credentials.GetCredentialResponse;
import androidx.credentials.exceptions.GetCredentialCancellationException;
import androidx.credentials.exceptions.GetCredentialException;
import androidx.credentials.exceptions.NoCredentialException;

import com.google.android.libraries.identity.googleid.GetGoogleIdOption;
import com.google.android.libraries.identity.googleid.GoogleIdTokenCredential;

/**
 * A única peça em Java do app (o dono escolheu-a a 01/01/2027, para a folha das contas do Google aparecer por cima do app).
 * O Android só entrega essa folha a quem lhe der um objeto Java para a resposta: aqui pede-se, recebe-se e passa-se ao C++
 * (studio_googlesheet.hpp). Não guarda nada, não decide nada e não desenha nada.
 */
public final class Folha {
    private Folha() {}

    /** A resposta, para o C++ (RegisterNatives). [erro]: 0 = veio o token, 1 = a pessoa desistiu, 2 = não há conta Google, 3 = outra falha. */
    static native void chegou(String token, int erro);

    /** Abre a folha. [cliente]: o ID do cliente Web do Google; [nonce]: o sha256 (hex) do segredo que fica no C++. */
    public static void abrir(Activity atividade, String cliente, String nonce) {
        try {
            GetGoogleIdOption conta = new GetGoogleIdOption.Builder()
                    .setServerClientId(cliente)
                    .setFilterByAuthorizedAccounts(false)
                    .setAutoSelectEnabled(false)
                    .setNonce(nonce)
                    .build();
            GetCredentialRequest pedido = new GetCredentialRequest.Builder().addCredentialOption(conta).build();
            CredentialManager.create(atividade).getCredentialAsync(atividade, pedido, new CancellationSignal(), atividade.getMainExecutor(),
                    new CredentialManagerCallback<GetCredentialResponse, GetCredentialException>() {
                        @Override
                        public void onResult(GetCredentialResponse resposta) {
                            Credential c = resposta.getCredential();
                            if (c instanceof CustomCredential && GoogleIdTokenCredential.TYPE_GOOGLE_ID_TOKEN_CREDENTIAL.equals(c.getType())) {
                                try {
                                    chegou(GoogleIdTokenCredential.createFrom(c.getData()).getIdToken(), 0);
                                } catch (Exception e) {
                                    chegou(null, 3);
                                }
                            } else {
                                chegou(null, 3);
                            }
                        }

                        @Override
                        public void onError(GetCredentialException e) {
                            chegou(null, e instanceof GetCredentialCancellationException ? 1 : e instanceof NoCredentialException ? 2 : 3);
                        }
                    });
        } catch (Throwable e) {
            chegou(null, 3);
        }
    }
}
