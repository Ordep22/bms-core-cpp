#pragma once
#include "bms\IState.hpp"
#include "bms\SafetyMonitor.hpp"
#include "bms\States.hpp"
#include "bms\Types.hpp"

namespace bms{

// Papel "Context" do padrão State. Núcleo do Req. 3.
//
// Responsabilidades:
//   - guardar o estado atual e DELEGAR o evento a ele;
//   - executar a troca de estado (onExit -> troca -> onEntry);
//   - ser dono do SafetyMonitor e dos três estados.
//
// Req. 8: nada aqui usa new. O monitor e os estados são MEMBROS por valor;
//         current_ só aponta para um deles.
//
// [1] Por que este header inclui States.hpp, e não apenas declara as
//     classes antecipadamente? (pense: membro por VALOR exige tipo completo)
// [2] Por que States.cpp inclui este header, e não o contrário? Desenhe a
//     seta de dependência dos includes e procure o ciclo.


class CoreController
{
    public:

        CoreController() = default;

        //Entra do estado incial (chama o onEntry do Boot)
        void start();

        //UM ciclo: o monitor classifica a amostra e o estado atual decide
        //Tempo constante, sem alocação (Req. 8) 
        void tick(const BatteryTelemetry& sample);

        //Entrega um evento direto ao estado atual, sem passar pelo monitor.
        //Existe par o tick() usae e para os TESTES da máquina de estados
        //não depende de valores de tensão/corrente
        void dispatch(SafetyEvent event);

        //Chamado pelos ESTADOS para pedir a troca.
        void transitionTo(SystemState nextState);

        SystemState state() const;

        //Modeo de caracterização (bancada). Só nele o rearme é aceito (P3)
        void setCharacterizationMode(bool enabled);
        
        // Rearme explícito (P3). Devolve true se foi ACEITO.
        // Aceito somente se: estado atual é EmergencyFailsafe E
        // caracterização ligada. Destino: Boot.
        bool requestRearm();
        

    private:
        SafetyMonitor monitor_{};
        BootState  boot_{};
        NominalState nominal_{};
        FailsafeState failsafe_{};
        IState* currente_{&boot_};
        bool characterization_{false};
};
}//namespace bms





